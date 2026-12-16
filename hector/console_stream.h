#pragma once

#include <stdint.h>
#include <stdbool.h>

// [ANALOG] telemetry stream for the dia Key Tester (tools/dia.html, aroun/dmk).
//
// dia (the WebHID configurator from the DMK project) animates the press
// depth of analog keys from plain text lines on the QMK debug console (the
// HID interface CONSOLE_ENABLE = yes builds: usage page 0xFF31, usage 0x74,
// 32-byte reports). The line format is fixed by dia's parser:
//
//   [ANALOG] R<row> C<col> : raw=<raw> base=<baseline> peak=<bottom> travel=<0..100>% DN|UP
//
// rows/cols are full-matrix coordinates (8x6), matching the layout in
// via/hector.json, so dia maps each line onto the right keycap: the fill
// height and the percent badge come from travel, DN/UP drive the pressed
// highlight, raw/base/peak feed the hover inspector. The toggle must be
// named id_kbd_debug_analog in the definition: that is the binding dia's
// "Enable Analog Stream" button looks up.
//
// Only the keys scanned by the locally-USB'd half hold live values: the
// split link carries matrix bits, not raw travel, so the other half's
// keycaps stay quiet; the same limitation as the id_realtime_travel
// endpoint (see via_config.c).

bool console_stream_enabled(void);
void console_stream_set_enabled(bool on);

// Called from the matrix scan for every locally scanned key, right after
// the press decision. Prints a line only when the key moved enough to
// deserve one (DMK HHKB-style throttling), so an idle keyboard produces
// no USB traffic.
void console_stream_sample(uint8_t row, uint8_t col, bool pressed);
