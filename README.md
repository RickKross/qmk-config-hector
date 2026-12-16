# QMK config for Hector

QMK configuration for [**Hector**](https://github.com/RickKross/hector) — a 38-key split keyboard inspired by [TOTEM](https://github.com/GEIGEIGEIST/TOTEM) / Totem MX: MX-compatible magnetic (Hall effect) switches, custom matrix scanning on pure QMK.

This repository contains the keyboard definition (`hector/`) and a platform patch for pin B11 (`platforms/chibios/drivers/analog.c`). It is meant to be symlinked into a local `qmk_firmware` tree (not used as QMK userspace).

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
- **Oversampling ×16** — the STM32 ADC is native 12-bit; summing 16 samples gives 14-bit effective depth, and measuring distance from the ADC midpoint folds any magnet polarity onto one 0…8192 strength scale.
- **Auto-calibration** — on startup and during use, each key tracks its own released baseline and bottomed bound (slow drift recovery, span shrink after a switch swap). A never-pressed key uses an assumed span (`DEFAULT_SPAN_RAW`), so it actuates right after boot.
- **Travel conversion** — the calibrated span maps linearly onto the configured switch travel (`full_travel_mm10`, default 4.0 mm) in 0.1 mm steps.

### Actuation modes

Compile-time defaults in `rapid_trigger.h` (values in 0.1 mm units, "mm10"), overridable at runtime via VIA in the `via` keymap (see below):

| Mode | Behavior |
|---|---|
| **Threshold** (default) | Press when the key reaches the static actuation point (default 2.0 mm); release `static_hysteresis` above it (default 0.3 mm, anti-chatter hysteresis; the effective point is clamped strictly below actuation and at least ~5% of the total travel). |
| **Rapid Trigger** | The first press still fires at the actuation point; after that, re-presses and releases follow key movement through separate press/release sensitivities (default 0.3 mm), with a 0.3 mm bottom dead zone against flicker. Disabled by default (`DEFAULT_RAPID_TRIGGER_ENABLED false`). |

### Sensitivity tuning

Compile-time defaults live in `hector/rapid_trigger.h`:

| Macro | Default | Description                                              |
|---|---|---|
| `DEFAULT_RAPID_TRIGGER_ENABLED` | `false` | Enable rapid trigger                                     |
| `DEFAULT_ACTUATION_MM10` | `20` | Static actuation point, 0.1 mm units (2.0 mm)            |
| `DEFAULT_STATIC_HYSTERESIS_MM10` | `3` | Static-mode release hysteresis above actuation (0.3 mm)  |
| `DEFAULT_RT_PRESS_MM10` | `3` | Rapid trigger re-press sensitivity (0.3 mm)              |
| `DEFAULT_RT_RELEASE_MM10` | `3` | Rapid trigger release sensitivity (0.3 mm)               |
| `DEFAULT_FULL_TRAVEL_MM10` | `40` | Switch total travel length (4.0 mm)                      |

Behavior constants in `hector/config.h`:

| Macro | Default | Description                                              |
|---|---|---|
| `BOTTOM_DEADZONE_MM10` | `3` | Rapid-release dead zone at the bottom (0.3 mm)           |
| `MIN_ACTUATION_DELTA` | `200` | Minimum signal range required to detect a press          |
| `DEFAULT_SPAN_RAW` | `1600` | Assumed raw span until a key records its first real press |

### Runtime tuning (VIA v3 Custom UI)

The `via` keymap adds a VIA Custom UI (`via/hector.json`) under **Magnetic Switches** (*Actuation* and *Console* pages). All values are in tenths of a millimetre: 20 means 2.0 mm.

* **Switch total travel** — 2.0–5.0 mm, default 4.0 mm. Every other value is scaled against it, so keep it accurate for your switches.
* **Enable Rapid Trigger** — toggle between the static actuation point and rapid trigger;
* **Release Hysteresis** — 0.1–2.0 mm, default 0.3 mm (visible when rapid trigger is off). The effective release point is gated strictly below the actuation point and no lower than ~5% of the total travel, so an extreme value cannot leave a key stuck;
* **Actuation Point** — 0.2–3.5 mm, default 2.0 mm. In rapid mode it still gates the first press;
* **RT Release Sensitivity** — 0.1–2.0 mm, default 0.3 mm (visible when rapid trigger is on);
* **RT Press Sensitivity** — 0.1–2.0 mm, default 0.3 mm (visible when rapid trigger is on);
* **Console stream** — telemetry toggle for the dia key tester (see below).

To use it:

```bash
make hector:via:flash   # flash whichever half is on USB
```

Then in the [VIA app](https://usevia.app/): Settings → *Show design tab* → Design → *Load*, and pick `via/hector.json`.

Tip: the sliders show their current value only when the app setting Settings → *Slider Mode* → *Slider & Show Value* (or *Slider & Input Field*, which also allows typing an exact number) is enabled — the app default is *Slider Only*. This is an app-wide setting; keyboard definitions cannot force it.

How it fits together:

* Settings are stored in EEPROM and survive reflashing; words saved by older firmware layouts are migrated automatically on first boot. In the `via` keymap a saved value overrides the compile-time defaults; the `default` keymap ignores (without clearing) any saved word and always uses the defaults.
* The master half pushes the settings to the slave over the split link (custom RPC transaction, re-sent periodically), because each half runs its own analog key detection. A re-plugged interconnect cable self-heals.
* Switching the mode or sensitivity resets the tracked rapid-trigger extremes, so keys cannot get stuck mid-change.

Vial is not planned: it only configures the keymap, not the custom (magnetic) features.

### dia Key Tester telemetry

[dia](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/dev/tools/dia.html) ([source](https://github.com/aroum/dmk/blob/dev/tools/dia.html)) is a WebHID configurator for analog magnetic keyboards from the DMK project — an analog of [VIA](https://usevia.app/) with a live key tester that tracks the analog signal of every key (press depth, raw value, baseline and peak).

**Recommended:** dia is the recommended configurator over the older VIA app — it works with the same `via/hector.json` definition and adds the live key tester. The VIA app remains supported for the keymap and the magnetic settings.

Hector feeds dia through QMK's HID debug console. Load `via/hector.json` in dia's Design tab (*Load Draft Definition → Load JSON*) so dia has the layout and controls; the `via` keymap build enables the console (`CONSOLE_ENABLE = yes` in `keymaps/via/rules.mk`), while the `default` build deliberately leaves it out, so the daily firmware carries no diagnostics interface. With **Magnetic Switches → Console → Console stream** switched on (in dia: *Enable Analog Stream*), the firmware prints one line per key event in the format dia's parser expects, and dia maps the lines onto the keycaps using the same 8x6 matrix coordinates:

```
[ANALOG] R<row> C<col> : raw=<raw> base=<baseline> peak=<bottom> travel=<0..100>% DN|UP
```

*travel* drives the fill height and the percent badge, `DN`/`UP` the pressed highlight, and raw/base/peak the hover inspector. Output is throttled (a line on every press/release transition, when raw moved noticeably, and a final `travel=0% UP` once a released key comes to rest), so an idle keyboard produces no USB traffic. The flag is RAM-only: off after a reboot and never saved to EEPROM.

**Note:** the dia key tester only works for the master half (the half on USB); the other half's keycaps stay quiet because the split link carries matrix bits, not raw travel.

### Keymap layers (`keymaps/default/keymap.c`, shared with `keymaps/via`)

| Layer | Purpose                                                                          |
|---|---|
| `_BASE` | Base QWERTY with home row mods (Ctrl/Alt/Gui/Shift on ASDF and mirrored on JKL;) |
| `_LEFT` | Function keys F1–F12, numpad                                                     |
| `_RIGHT` | Navigation, arrows, Page Up/Down                                                 |
| `_ADJUST` | Media, volume, Caps Lock, Bootloader mode                                        |

Keymap-wide behavior (`config.h`, `rules.mk`):

* **Home row mods** — mod-taps (`TAPPING_TERM 200` ms): `A S D F` = Ctrl/Alt/Gui/Shift, mirrored `; L K J` = Ctrl/Alt/Gui/Shift, plus `Tab` = layer-tap to `_LEFT`.
* **Combos** — `D + F` = `-`, `J + K` = Backspace, `J + K + L` = `'`; `COMBO_TERM 35` ms to avoid misfires on fast same-hand bigrams.
* **Caps Word** — hold both home-row shifts `F` and `J` to turn it on (`CAPS_WORD_ENABLE`, `BOTH_SHIFTS_TURNS_ON_CAPS_WORD`).
* **Auto Shift** — on symbol keys only (`NO_AUTO_SHIFT_ALPHA`, `NO_AUTO_SHIFT_TAB`), timeout tied to `TAPPING_TERM`.

### TODO

The firmware is usable day-to-day (~95% complete).

- [ ] Fine-tune Rapid Trigger values.
- [ ] Save per-key calibration results to EEPROM.
- [ ] Rev2 with `STM32F303xC` MCU to more clear firmware without patches.

## Repository structure

```
hector/
├── keyboard.json      # metadata, matrix pins, split, layout
├── config.h           # behavior macros, thresholds, serial, split
├── matrix.c           # custom magnetic key scanning
├── analog_dma.c/h     # ADC DMA reading + oversampling
├── travel.c/h         # calibration, raw → travel mm conversion
├── rapid_trigger.c/h  # rapid trigger config + state machine
├── console_stream.c/h # dia Key Tester [ANALOG] console telemetry
├── via_config.c       # settings: EEPROM, split sync, VIA custom UI
├── utils.c/h          # map(), min/max, debug pin names
├── board.h            # STM32F303xE, HSE 8 MHz
├── rules.mk           # sources, auto shift, caps word, combo
├── keymaps/default/   # default keymap
└── keymaps/via/       # same keymap + VIA_ENABLE (+ CONSOLE_ENABLE)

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

### 4. Compile

```bash
cd /path/to/qmk_firmware
make hector:default          # build
make hector:via              # variant with the VIA UI and the dia console stream
```

## Flashing

```bash
make hector:default:flash    # flash the half on USB via DFU
make hector:via:flash        # same, with the VIA UI and the dia console stream
```

**First flash of each half (one-time).** Handedness is stored in the (emulated) EEPROM (`EE_HANDS` in `config.h`), so each half needs one initial flash that writes it:

```bash
make hector:default:dfu-util-split-left    # into the LEFT half
make hector:default:dfu-util-split-right   # into the RIGHT half
```

Any keymap works for the first flash; afterwards regular `make hector:<keymap>:flash` to either half keeps EEPROM (and handedness) intact across keymap changes.

**USB can go into either half.** The half on USB becomes the master; handedness comes from `EE_HANDS` EEPROM, so each half always scans its own keys whichever is master. `SERIAL_USART_PIN_SWAP` swaps TX/RX on the master, making the interconnect wiring role-symmetric — both orientations work. The other half waits `SPLIT_USB_TIMEOUT` (500 ms) at boot before assuming the slave role. One `via`-keymap gotcha: a saved settings word lives in the EEPROM of the half that was master at save time, so after moving USB to the other half the `default`-like values apply until you save again.

### Bootloader

Enter the bootloader in two ways:

- Press and hold **BOOT** button on the PCB while plugging the cable (or shortly pressing **RESET** button). Or short the corresponding pads with tweezers/wires...
- `QK_BOOT` key on the `_ADJUST` layer.

Bootloader: **STM32 DFU** (`dfu-util`).

## Links

- Reddit intro: [Meet Hector — a 38-key split Hall Effect keyboard](https://www.reddit.com/r/ErgoMechKeyboards/comments/1uvhjc0/meet_hector_a_38key_split_hall_effect_keyboard/)
- Physical layout inspiration: [TOTEM](https://github.com/GEIGEIGEIST/TOTEM)

## License

GPL-2.0 — see [LICENSE](LICENSE).
