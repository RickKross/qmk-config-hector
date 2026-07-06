# WIP: Hector

## todo: fill readme

You must copy or modify file `platforms/chibios/drivers/analog.c` adding `case B11: return TO_MUX( ADC_CHANNEL_IN14, 1 );` in switch-case inside section `#elif defined(STM32F3XX)`. Otherwise one key will not work.
This repo contains modified file (line 197), but do not tracks changes in original repo.

Build firmware:

    make hector:default

Flashing firmware:

    make hector:default:flash

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information. Brand new to QMK? Start with our [Complete Newbs Guide](https://docs.qmk.fm/#/newbs).

## Bootloader

Enter the bootloader in 2 ways:

* **Physical reset button**: Briefly press the button on the back of the PCB or short the pads instead
* **Keycode in layout**: Press the key mapped to `QK_BOOT` if it is available
