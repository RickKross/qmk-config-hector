# QMK config for Hector

Hector is 38 key [TOTEM](https://github.com/GEIGEIGEIST/TOTEM)-like split keyboard, but in MX-size and magnetic.qmk

Here in rev1 I use MCU `STM32F303xE`, but natively QMK makes no distinction beyond `STM32F303` and by default it works with `STM32F303xC`, which has a slightly different pinout. I use pin B11, but `xC` doesn't. So you need to specify it manually.
You must copy or modify the file `qmk_firmware/platforms/chibios/drivers/analog.c`, adding `case B11: return TO_MUX( ADC_CHANNEL_IN14, 1 );` in the switch-case inside the section `#elif defined(STM32F3XX)` (at line 197). Otherwise one key will not work.
This repo contains the modified file, but does not track changes in the original repo.

todo: fill rest of readme
