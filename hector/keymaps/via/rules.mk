VIA_ENABLE = yes

# QMK debug console (usage page 0xFF31 / usage 0x74, 32-byte reports): dia's
# Key Tester reads the [EC] travel telemetry from it (console_stream.c).
# Deliberately absent from the default keymap, so the daily firmware does
# not carry a diagnostics interface.
CONSOLE_ENABLE = yes
