#pragma once

#include_next <board.h>

#undef STM32F303xC
#define STM32F303xE

#undef STM32_HSECLK
#define STM32_HSECLK 8000000
#define STM32_HSE_BYPASS TRUE
