# QMK config for Hector

QMK configuration for **Hector** — a 38-key split keyboard inspired by [TOTEM](https://github.com/GEIGEIGEIST/TOTEM) / Totem MX: MX-compatible magnetic (Hall effect) switches, custom matrix scanning on pure QMK.

This repository contains the keyboard definition (`hector/`) and a platform patch for pin B11 (`platforms/chibios/drivers/analog.c`). It is meant to be symlinked into a local `qmk_firmware` tree (not used as QMK userspace).

The firmware is usable day-to-day (~95% complete). Remaining work is mostly Rapid Trigger tuning.

## Hardware (firmware-relevant)

| Parameter | Value |
|---|---|
| Layout | 38 keys, split |
| Switches | Magnetic / Hall effect (analog) |
| MCU | STM32F303**xE** / STM32F303RE (not `xC` — different pinout; B11 is used) |
| Split link | USART full duplex over a normal USB-C ↔ USB-C cable, pin `A9`, 921600 baud |

`board.h` forces `STM32F303xE`, because QMK builds for `STM32F303xC` by default. That variant does not expose pin **B11**, which one of the keys uses.

The MCU has enough ADC inputs to wire every Hall sensor directly (no external multiplexers), which is what enables continuous DMA sampling of all keys.

## Firmware features

### Analog matrix scanning

Custom scanning replaces a digital matrix (`matrix.c` + `analog_dma.c`):

- **4 ADC + DMA** — continuous conversion of all analog pins with CPU barely involved.
- **Scan rate** — around **3000** matrix scans per second.
- **Oversampling ×16** — the STM32 ADC is native 12-bit, but only a fraction of the raw range is usable (polarity, magnet strength, sensor precision — roughly ~25% in practice). The firmware oversamples toward 14-bit effective depth, then maps each key’s usable span back to a full **0…4095** (`MAX_RANGE`) scale — about **4096 levels** across ~4 mm travel (~0.001 mm resolution).
- **Polarity-agnostic** — strength is measured as distance from the ADC midpoint, so any magnet polarity works, and polarities can be mixed on the same board.
- **Auto-calibration** — on startup and during use, each key tracks its own released/pressed bounds; thresholds adapt over time.

### Actuation modes

Defaults in `config.h`, overridable at runtime via VIA (see below):

| Mode | Behavior |
|---|---|
| **Threshold** (default) | Maps the 4096-level travel to 0–100%; press when `ACTUATION_PERCENT` is reached (default 50%). |
| **Rapid Trigger** | Uses the full 4096 levels for relative press/release detection via `RAPID_TRIGGER_SENSITIVITY`. Disabled by default (`RAPID_TRIGGER_ENABLED false`) pending fine-tuning. |

### Runtime tuning (VIA v3 Custom UI)

The `via` keymap adds a VIA Custom UI (`via/hector.json`) with three controls:

* **Rapid Trigger** — toggle between the static actuation point and rapid trigger;
* **Actuation Point** — 15–85 % slider (visible when rapid trigger is off);
* **Rapid Trigger Sensitivity** — 50–500 slider, default 100 (visible when rapid trigger is on).

How it fits together:

* Settings are stored in EEPROM and survive reflashing. In the `via` keymap a saved value overrides the `config.h` defaults; the `default` keymap always uses the `config.h` values and ignores (without clearing) any EEPROM copy saved earlier.
* The master half pushes the settings to the slave over the split link (custom RPC transaction, re-sent periodically), because each half runs its own analog key detection. A re-plugged interconnect cable self-heals.
* Switching the mode or sensitivity resets the tracked rapid-trigger extremes, so keys cannot get stuck mid-change.

To use it:

```bash
make hector:via:flash   # flash whichever half is on USB
```

Then in the [VIA app](https://usevia.app/): Settings → *Show design tab* → Design → *Load*, and pick `via/hector.json`.

Tip: the sliders show their current value only when the app setting Settings → *Slider Mode* → *Slider & Show Value* (or *Slider & Input Field*, which also allows typing an exact number) is enabled — the app default is *Slider Only*. This is an app-wide setting; keyboard definitions cannot force it.

### Keymap layers (`keymaps/default/keymap.c`, shared with `keymaps/via`)

| Layer | Purpose                                                                          |
|---|-------------------------------------------------------------------------------------|
| `_BASE` | Base QWERTY with home row mods (Ctrl/Alt/Gui/Shift on ASDF and mirrored on JKL;) |
| `_LEFT` | Function keys F1–F12, numpad                                                     |
| `_RIGHT` | Navigation, arrows, Page Up/Down                                                 |
| `_ADJUST` | Media, volume, Caps Lock, Bootloader mode                                        |

### TODO

- [ ] Fine-tune Rapid Trigger values.
- [ ] Save per-key calibration results to EEPROM.
- [ ] Rev2 with `STM32F303xC` MCU to more clear firmware without patches.

Vial is not planned, because only thing configurable with it is keymap, not custom (magnetic) features.

## Repository structure

```
hector/
├── keyboard.json      # metadata, matrix pins, split, layout
├── config.h           # analog thresholds, rapid trigger, serial
├── matrix.c           # custom magnetic key scanning
├── analog_dma.c/h     # ADC DMA reading + oversampling
├── rapid_trigger.h    # rapid trigger config
├── via_config.c       # settings: EEPROM, split sync, VIA custom UI
├── utils.c/h          # map(), min/max, debug pin names
├── board.h            # STM32F303xE, HSE 8 MHz
├── rules.mk           # sources, auto shift, combo
├── keymaps/default/   # default keymap
└── keymaps/via/       # same keymap + VIA_ENABLE

via/hector.json                       # VIA definition with the Custom UI
platforms/chibios/drivers/analog.c   # QMK patch: B11 pin support
```

## Building

### 1. Environment

You need a [configured QMK build environment](https://docs.qmk.fm/#/getting_started_build_tools). New to QMK? Start with the [Complete Newbs Guide](https://docs.qmk.fm/#/newbs).

### 2. Link the keyboard into `qmk_firmware`

```bash
ln -s /path/to/qmk-config-hector/hector /path/to/qmk_firmware/keyboards/
```

### 3. Patch `analog.c` for pin B11

QMK's default `STM32F3XX` analog map does not include **B11**. Copy or merge this repo's patched file into your QMK tree:

```bash
cp /path/to/qmk-config-hector/platforms/chibios/drivers/analog.c \
   /path/to/qmk_firmware/platforms/chibios/drivers/analog.c
```

Or add the missing case manually under `#elif defined(STM32F3XX)`:

```c
case B11: return TO_MUX( ADC_CHANNEL_IN14, 1 );
```

Without this patch, one key will not work.

### 4. Compile and flash

```bash
cd /path/to/qmk_firmware
make hector:default          # build
make hector:default:flash    # flash via DFU
make hector:via:flash        # variant with the VIA UI
```

**First flash of each half (one-time).** Handedness is stored in the (emulated) EEPROM (`EE_HANDS` in `config.h`), so each half needs one initial flash that writes it:

```bash
make hector:default:dfu-util-split-left    # into the LEFT half
make hector:default:dfu-util-split-right   # into the RIGHT half
```

Any keymap works for the first flash; afterwards regular `make hector:<keymap>:flash` to either half keeps EEPROM (and handedness) intact across keymap changes.

**USB can go into either half.** The half on USB becomes the master; handedness comes from `EE_HANDS` EEPROM, so each half always scans its own keys whichever is master. `SERIAL_USART_PIN_SWAP` swaps TX/RX on the master, making the interconnect wiring role-symmetric — both orientations work. The other half waits `SPLIT_USB_TIMEOUT` (500 ms) at boot before assuming the slave role. One `via`-keymap gotcha: a saved settings word lives in the EEPROM of the half that was master at save time, so after moving USB to the other half the `default`-like values apply until you save again.

## Sensitivity tuning

Parameters in `hector/config.h` (compile-time defaults — in the `via` keymap a value saved through the VIA UI takes precedence; the `default` keymap always uses these values):

| Macro | Default | Description                                              |
|---|---|----------------------------------------------------------|
| `ACTUATION_PERCENT` | `50` | Actuation threshold as % of travel (without rapid trigger) |
| `RAPID_TRIGGER_ENABLED` | `false` | Enable rapid trigger                                     |
| `RAPID_TRIGGER_SENSITIVITY` | `100` | RT sensitivity (lower = more sensitive, but noisier)     |
| `MIN_ACTUATION_DELTA` | `200` | Minimum signal range required to detect a press          |
| `DEADZONE_DELTA` | `400` | Dead zone at the edges of the range                      |

## Flashing (bootloader)

Enter the bootloader in two ways:

- Press and hold **BOOT** button on the PCB while plugging the cable (or shortly pressing **RESET** button). Or short the corresponding pads with tweezers/wires/...
- `QK_BOOT` key on the `_ADJUST` layer.

Bootloader: **STM32 DFU** (`dfu-util`).

## Links

- Reddit intro: [Meet Hector — a 38-key split Hall Effect keyboard](https://www.reddit.com/r/ErgoMechKeyboards/comments/1uvhjc0/meet_hector_a_38key_split_hall_effect_keyboard/)
- Physical layout inspiration: [TOTEM](https://github.com/GEIGEIGEIST/TOTEM)

## License

GPL-2.0 — see [LICENSE](LICENSE).
