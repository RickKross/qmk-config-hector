SRC += utils.c
SRC += analog_dma.c
SRC += travel.c
SRC += rapid_trigger.c
SRC += matrix.c
SRC += via_config.c
SRC += console_stream.c

DFU_ARGS = -a 0 -s 0x08000000:leave

ANALOG_DRIVER_REQUIRED = yes

AUTO_SHIFT_ENABLE = yes
CAPS_WORD_ENABLE = yes
COMBO_ENABLE = yes
EXTRAKEY_ENABLE = yes
