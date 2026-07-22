# QMK config for Hector

QMK configuration for **Hector** — a 38-key split keyboard inspired by [TOTEM](https://github.com/GEIGEIGEIST/TOTEM) / Totem MX: MX-compatible magnetic (Hall effect) switches, custom matrix scanning on pure QMK.

This repository contains the keyboard definition (`hector/`) and a platform patch for pin B11 (`platforms/chibios/drivers/analog.c`). It is meant to be symlinked into a local `qmk_firmware` tree (not used as QMK userspace).

The firmware is usable day-to-day (~95% complete). Remaining work is mostly Rapid Trigger tuning and VIA support for magnetic settings.

## Hardware (firmware-relevant)

| Parameter | Value |
|---|---|
| Layout | 38 keys, split |
| Switches | Magnetic / Hall effect (analog) |
| MCU | STM32F303**xE** / STM32F303RE (not `xC` — different pinout; B11 is used) |
| Split link | USART full duplex over a normal USB-C ↔ USB-C cable, pin `A9`, 115200 baud |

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

Configured in `config.h`:

| Mode | Behavior |
|---|---|
| **Threshold** (default) | Maps the 4096-level travel to 0–100%; press when `ACTUATION_PERCENT` is reached (default 50%). |
| **Rapid Trigger** | Uses the full 4096 levels for relative press/release detection via `RAPID_TRIGGER_SENSITIVITY`. Currently disabled (`RAPID_TRIGGER_ENABLED false`) pending fine-tuning. |

### Keymap layers (`keymaps/default/keymap.c`)

| Layer | Purpose                                                                          |
|---|----------------------------------------------------------------------------------|
| `_QWERTY` | Base QWERTY with home row mods (Ctrl/Alt/Gui/Shift on ASDF and mirrored on JKL;) |
| `_LEFT` | Function keys F1–F12, numpad                                                     |
| `_RIGHT` | Navigation, arrows, Page Up/Down                                                 |
| `_ADJUST` | Media, volume, Caps Lock, Bootloader mode                                        |

### TODO

- [ ] Fine-tune Rapid Trigger values.
- [ ] Save per-key calibration results to EEPROM.
- [ ] **VIA** support (v3 Custom UI) to expose actuation point, RT sensitivity, and related magnetic settings at runtime. 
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
├── utils.c/h          # map(), min/max, debug pin names
├── board.h            # STM32F303xE, HSE 8 MHz
├── rules.mk           # sources, auto shift, combo
└── keymaps/default/   # default keymap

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
```

## Sensitivity tuning

Parameters in `hector/config.h`:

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
