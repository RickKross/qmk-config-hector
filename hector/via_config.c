// Magnetic switch settings: split-half sync, and — in VIA builds only —
// EEPROM persistence and the VIA v3 Custom UI.
//
// conf_rt (see rapid_trigger.c) drives analog key detection on *both* halves, so:
//  - the master half pushes the packed word to the slave via a split RPC
//    transaction, re-pushing periodically so a re-plugged cable self-heals;
//  - keymaps built with VIA_ENABLE = yes (keymaps/via) load the settings
//    from a single eeconfig word on boot (see the layout below), falling
//    back to the config.h defaults, and can edit them at runtime through
//    the Custom UI defined in via/hector.json;
//  - every other keymap (keymaps/default) always runs the compile-time
//    config.h defaults: the EEPROM word is neither read nor written there,
//    so a value saved earlier through VIA is ignored (and left intact).

#include "quantum.h"
#include "eeconfig.h"
#include "transactions.h"
#include "utils.h"
#include "via.h"

#include "rapid_trigger.h"
#include "travel.h"
#include "console_stream.h"

// VIA custom value ids, shared with via/hector.json
enum {
    id_rt_enabled = 1,
    id_rt_press_sensitivity,
    id_rt_actuation,
    id_rt_release_sensitivity,
    id_switch_travel,
    id_realtime_travel, // get-only debug endpoint, absent from the UI
    id_console_stream,  // dia Key Tester [ANALOG] stream, see console_stream.c
    id_static_hysteresis, // static-mode release hysteresis, mm10
};

// eeconfig_update_kb() word layout (v3):
//   [31:28] magic / format version (a nibble since v3, to fit the hysteresis)
//   [27:23] switch travel length, mm10 - FULL_TRAVEL_MM10_MIN
//   [22:17] static actuation point, mm10
//   [16:12] static release hysteresis, mm10
//   [11:7]  rapid trigger press sensitivity, mm10
//   [6:2]   rapid trigger release sensitivity, mm10
//   [1]     rapid trigger enabled
//   [0]     reserved (0)
#define MAGNETIC_CONFIG_MAGIC 0x03

// Layout of the obsolete v2 word (top-byte magic, no static hysteresis):
//   [31:24] magic / format version
//   [23:19] switch travel length, mm10 - FULL_TRAVEL_MM10_MIN
//   [18:13] static actuation point, mm10
//   [12:8]  rapid trigger press sensitivity, mm10
//   [7:3]   rapid trigger release sensitivity, mm10
//   [2]     reserved (0)
//   [1]     rapid trigger enabled
//   [0]     reserved (0)
#define MAGNETIC_CONFIG_MAGIC_V2 0x02

// Layout of the obsolete v1 word (percent/count based, see git history):
//   [31:24] magic / format version
//   [23:8]  rapid trigger sensitivity, counts on the old 0..4095 scale
//   [7]     rapid trigger enabled
//   [6:0]   static actuation point, percent of full travel
#define MAGNETIC_CONFIG_MAGIC_V1 0x01

// split sync cadence, ms
#define MAGNETIC_SYNC_PERIOD 500 // re-push of an unchanged config
#define MAGNETIC_SYNC_RETRY 100  // backoff between failed attempts

static uint32_t magnetic_config_pack(void) {
    // defensive: no writer may store a sub-minimum travel, but if one ever
    // does, the subtraction below would wrap and shift garbage into the word
    uint8_t full = conf_rt.full_travel_mm10 < FULL_TRAVEL_MM10_MIN ? FULL_TRAVEL_MM10_MIN : conf_rt.full_travel_mm10;
    return ((uint32_t)MAGNETIC_CONFIG_MAGIC << 28)
         | ((uint32_t)(full - FULL_TRAVEL_MM10_MIN) << 23)
         | ((uint32_t)conf_rt.actuation_mm10 << 17)
         | ((uint32_t)conf_rt.static_hysteresis_mm10 << 12)
         | ((uint32_t)conf_rt.rt_press_mm10 << 7)
         | ((uint32_t)conf_rt.rt_release_mm10 << 2)
         | ((uint32_t)(conf_rt.enabled ? 1 : 0) << 1);
}

// Applies a packed config word, falling back to the defaults for
// out-of-range fields. Resets rapid trigger tracking when anything actually
// changed, so a mode switch cannot leave keys stuck in a stale state.
static void magnetic_config_apply(uint32_t raw) {
    uint32_t before = magnetic_config_pack();

    uint8_t full    = ((raw >> 23) & 0x1F) + FULL_TRAVEL_MM10_MIN;
    uint8_t act     = (raw >> 17) & 0x3F;
    uint8_t hyst    = (raw >> 12) & 0x1F;
    uint8_t press   = (raw >> 7) & 0x1F;
    uint8_t release = (raw >> 2) & 0x1F;
    bool    enabled = (raw >> 1) & 0x1;

    if (full < FULL_TRAVEL_MM10_MIN || full > FULL_TRAVEL_MM10_MAX) {
        full = DEFAULT_FULL_TRAVEL_MM10;
    }
    if (act < ACTUATION_MM10_MIN || act > ACTUATION_MM10_MAX) {
        act = DEFAULT_ACTUATION_MM10;
    }
    if (hyst < STATIC_HYSTERESIS_MM10_MIN || hyst > STATIC_HYSTERESIS_MM10_MAX) {
        hyst = DEFAULT_STATIC_HYSTERESIS_MM10;
    }
    if (press < RT_SENSITIVITY_MM10_MIN || press > RT_SENSITIVITY_MM10_MAX) {
        press = DEFAULT_RT_PRESS_MM10;
    }
    if (release < RT_SENSITIVITY_MM10_MIN || release > RT_SENSITIVITY_MM10_MAX) {
        release = DEFAULT_RT_RELEASE_MM10;
    }
    // invariant: the actuation point must stay below the full travel length,
    // otherwise the travel can never reach it and every key goes dead. Both
    // fields passed their own range checks, so a violation (e.g. a crafted
    // EEPROM word) deflates actuation rather than falling back to a default.
    if (act >= full) {
        act = full - 1;
    }

    conf_rt.full_travel_mm10       = full;
    conf_rt.actuation_mm10         = act;
    conf_rt.static_hysteresis_mm10 = hyst;
    conf_rt.rt_press_mm10          = press;
    conf_rt.rt_release_mm10        = release;
    conf_rt.enabled                = enabled;

    if (magnetic_config_pack() != before) {
        rapid_trigger_reset_states();
    }
}

// EEPROM persistence is a VIA-only feature: without VIA_ENABLE (the default
// keymap) conf_rt keeps its config.h compile-time values and any previously
// saved word is ignored, not cleared.
#if defined(VIA_ENABLE)
static void magnetic_config_save(void) {
    eeconfig_update_kb(magnetic_config_pack());
}

static void magnetic_config_load(void) {
    uint32_t raw = eeconfig_read_kb();

    if ((raw >> 28) == MAGNETIC_CONFIG_MAGIC) {
        magnetic_config_apply(raw);
        return;
    }

    // One-time v1 -> v3 transition, to be deleted someday: a user upgrading
    // from the percent/count firmware keeps an approximate version of their
    // old settings instead of losing them; the old scales are re-based onto
    // the default 4.0 mm travel. The word is re-saved in the v3 layout right
    // away, so this runs at most once per EEPROM.
    if ((raw >> 24) == MAGNETIC_CONFIG_MAGIC_V1) {
        uint16_t sensitivity = (raw >> 8) & 0xFFFF;
        bool     enabled     = (raw >> 7) & 0x1;
        uint8_t  percent     = raw & 0x7F;

        // old percent-of-travel -> mm10, rounded to nearest
        uint16_t act_mm10 = ((uint32_t)percent * DEFAULT_FULL_TRAVEL_MM10 + 50) / 100;
        // old counts were a fraction of the same 0..4095 span -> mm10
        uint16_t rt_mm10 = ((uint32_t)sensitivity * DEFAULT_FULL_TRAVEL_MM10 + 2048) / 4095;

        conf_rt.full_travel_mm10       = DEFAULT_FULL_TRAVEL_MM10;
        conf_rt.actuation_mm10         = min(max(act_mm10, ACTUATION_MM10_MIN), ACTUATION_MM10_MAX);
        conf_rt.static_hysteresis_mm10 = DEFAULT_STATIC_HYSTERESIS_MM10;
        conf_rt.rt_press_mm10          = min(max(rt_mm10, RT_SENSITIVITY_MM10_MIN), RT_SENSITIVITY_MM10_MAX);
        conf_rt.rt_release_mm10        = conf_rt.rt_press_mm10;
        conf_rt.enabled                = enabled;
        magnetic_config_save();
        return;
    }

    // One-time v2 -> v3 transition: v2 stored the version in the top byte
    // and had no static hysteresis field. Repack the same fields into the
    // v3 layout (narrower version nibble, default hysteresis) and save.
    if ((raw >> 24) == MAGNETIC_CONFIG_MAGIC_V2) {
        uint32_t migrated = ((uint32_t)MAGNETIC_CONFIG_MAGIC << 28)
                          | ((raw & 0x00F80000u) << 4) // travel     [23:19] -> [27:23]
                          | ((raw & 0x0007E000u) << 4) // actuation  [18:13] -> [22:17]
                          | ((uint32_t)DEFAULT_STATIC_HYSTERESIS_MM10 << 12)
                          | ((raw & 0x00001F00u) >> 1) // rt press   [12:8]  -> [11:7]
                          | ((raw & 0x000000F8u) >> 1) // rt release [7:3]   -> [6:2]
                          | (raw & 0x00000002u);       // rt enabled [1]
        magnetic_config_apply(migrated);
        magnetic_config_save();
        return;
    }

    // nothing usable stored yet (or an unknown layout): factory defaults
    conf_rt.full_travel_mm10       = DEFAULT_FULL_TRAVEL_MM10;
    conf_rt.actuation_mm10         = DEFAULT_ACTUATION_MM10;
    conf_rt.static_hysteresis_mm10 = DEFAULT_STATIC_HYSTERESIS_MM10;
    conf_rt.rt_press_mm10          = DEFAULT_RT_PRESS_MM10;
    conf_rt.rt_release_mm10        = DEFAULT_RT_RELEASE_MM10;
    conf_rt.enabled                = DEFAULT_RAPID_TRIGGER_ENABLED;
    magnetic_config_save();
}
#endif

// --- split sync ------------------------------------------------------------
// The master half is the single source of truth: VIA (and EEPROM) live there,
// the slave just follows.

static void magnetic_config_sync_slave(uint8_t m2s_length, const void *m2s_buffer, uint8_t s2m_length, void *s2m_buffer) {
    (void)s2m_length;
    (void)s2m_buffer;

    if (m2s_length == sizeof(uint32_t)) {
        magnetic_config_apply(*(const uint32_t *)m2s_buffer);
    }
}

// last successfully pushed config; 0 is never a valid packed word
static uint32_t last_synced_raw = 0;
static uint32_t last_sync_time  = 0;
static uint32_t last_sync_try   = 0;

void keyboard_post_init_kb(void) {
#if defined(VIA_ENABLE)
    // only VIA builds restore from EEPROM; default keymap = config.h only
    magnetic_config_load();
#endif
    transaction_register_rpc(RPC_ID_MAGNETIC_CONFIG, magnetic_config_sync_slave);
}

void housekeeping_task_kb(void) {
    if (!is_keyboard_master()) return;

    uint32_t raw     = magnetic_config_pack();
    bool     changed = raw != last_synced_raw;
    bool     periodic = last_synced_raw != 0 && timer_elapsed32(last_sync_time) >= MAGNETIC_SYNC_PERIOD;
    if (!changed && !periodic) return;

    // rate-limit attempts (including the very first one), so a missing slave
    // cannot flood the transport, and the slave gets time to boot
    if (last_sync_try != 0 && timer_elapsed32(last_sync_try) < MAGNETIC_SYNC_RETRY) return;

    last_sync_try = timer_read32();
    if (transaction_rpc_send(RPC_ID_MAGNETIC_CONFIG, sizeof(raw), &raw)) {
        last_synced_raw = raw;
        last_sync_time  = last_sync_try;
    }
}

// --- VIA v3 Custom UI ------------------------------------------------------
// VIA-only: without VIA_ENABLE there is no custom UI and no save path, so
// this handler (and the EEPROM save it calls) would be dead code.
#if defined(VIA_ENABLE)
// data = [ command_id, channel_id, value_id, value_data ]
// Wire widths per the VIA app: toggles and ranges with max <= 255 (all of
// the UI controls, whose values are mm10) send one byte.
//
// id_realtime_travel (6) is a get-only debug endpoint and has no UI control:
//   request:  value_data[0] = flat key index, row-major over the 8x6 matrix
//             (index = row * MATRIX_COLS + col), 0..47;
//   response: value_data carries four uint16 big-endian fields — travel_mm10,
//             raw, min_raw, max_raw — followed by one flags byte (bit0 =
//             span_assumed, the rest 0); 9 bytes total, written at the same
//             value_data offset the one-byte controls answer at.
//   An out-of-range index, or id_custom_set_value on this id, answers
//   id_unhandled. Only the keys scanned by the locally-USB'd half return
//   live data; the other half's matrix entries read zero.

void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    uint8_t *command_id        = &(data[0]);
    uint8_t *channel_id        = &(data[1]);
    uint8_t *value_id_and_data = &(data[2]);

    // __dmk_meta pseudo-control in via/hector.json ("id_dia_metadata",
    // channel 255, value 255): dia reads its board metadata from the
    // definition file, but usevia.app still fetches every control in the
    // menu tree, so answer its reads/writes/saves with a dummy value instead
    // of id_unhandled (which aborts the VIA menu loading).
    if (*channel_id == 255 && value_id_and_data[0] == 255) {
        if (*command_id == id_custom_get_value) {
            value_id_and_data[1] = 0;
        }
        return;
    }

    if (*channel_id != id_custom_channel) {
        *command_id = id_unhandled;
        return;
    }

    switch (*command_id) {
        case id_custom_set_value: {
            uint8_t  value_id = value_id_and_data[0];
            uint8_t *value    = &value_id_and_data[1];
            uint32_t before   = magnetic_config_pack();

            switch (value_id) {
                case id_rt_enabled:
                    conf_rt.enabled = value[0] ? 1 : 0;
                    break;

                case id_rt_press_sensitivity:
                    conf_rt.rt_press_mm10 = min(max(value[0], RT_SENSITIVITY_MM10_MIN), RT_SENSITIVITY_MM10_MAX);
                    break;

                case id_rt_actuation:
                    // keep the actuation point below the travel length (see
                    // magnetic_config_apply), or the travel can never reach
                    // it and every key goes dead
                    conf_rt.actuation_mm10 = min(max(value[0], ACTUATION_MM10_MIN), ACTUATION_MM10_MAX);
                    conf_rt.actuation_mm10 = min(conf_rt.actuation_mm10, conf_rt.full_travel_mm10 - 1);
                    break;

                case id_rt_release_sensitivity:
                    conf_rt.rt_release_mm10 = min(max(value[0], RT_SENSITIVITY_MM10_MIN), RT_SENSITIVITY_MM10_MAX);
                    break;

                case id_static_hysteresis:
                    // the effective release point is additionally gated in
                    // static_release_pt(), so an extreme value cannot stop a
                    // key from releasing
                    conf_rt.static_hysteresis_mm10 = min(max(value[0], STATIC_HYSTERESIS_MM10_MIN), STATIC_HYSTERESIS_MM10_MAX);
                    break;

                case id_switch_travel:
                    // the travel length rescales every per-key travel value,
                    // so a change must drop the rapid trigger anchors too —
                    // covered by the pack check below
                    conf_rt.full_travel_mm10 = min(max(value[0], FULL_TRAVEL_MM10_MIN), FULL_TRAVEL_MM10_MAX);
                    // shrinking the travel below the actuation point would
                    // leave the latter unreachable — deflate it to keep the
                    // actuation < travel invariant
                    conf_rt.actuation_mm10 = min(conf_rt.actuation_mm10, conf_rt.full_travel_mm10 - 1);
                    break;

                // diagnostics switch: RAM-only, never packed into the EEPROM
                // word (id_custom_save below leaves it alone) nor synced to
                // the slave half: only the USB'd master streams
                case id_console_stream:
                    console_stream_set_enabled(value[0] ? true : false);
                    break;

                // id_realtime_travel is get-only; falls through to unhandled

                default:
                    *command_id = id_unhandled;
                    break;
            }

            if (magnetic_config_pack() != before) {
                rapid_trigger_reset_states();
            }
            break;
        }

        case id_custom_get_value: {
            uint8_t  value_id = value_id_and_data[0];
            uint8_t *value    = &value_id_and_data[1];

            switch (value_id) {
                case id_rt_enabled:
                    value[0] = conf_rt.enabled;
                    break;

                case id_rt_press_sensitivity:
                    value[0] = conf_rt.rt_press_mm10;
                    break;

                case id_rt_actuation:
                    value[0] = conf_rt.actuation_mm10;
                    break;

                case id_rt_release_sensitivity:
                    value[0] = conf_rt.rt_release_mm10;
                    break;

                case id_switch_travel:
                    value[0] = conf_rt.full_travel_mm10;
                    break;

                case id_console_stream:
                    value[0] = console_stream_enabled() ? 1 : 0;
                    break;

                case id_static_hysteresis:
                    value[0] = conf_rt.static_hysteresis_mm10;
                    break;

                case id_realtime_travel: {
                    // value[0] held the requested flat key index on entry;
                    // the response overwrites it with the snapshot
                    uint8_t key = value[0];
                    if (key >= MATRIX_ROWS * MATRIX_COLS) {
                        *command_id = id_unhandled;
                        break;
                    }
                    travel_snapshot_t snap;
                    travel_snapshot(key / MATRIX_COLS, key % MATRIX_COLS, &snap);
                    value[0] = snap.travel_mm10 >> 8;
                    value[1] = snap.travel_mm10 & 0xFF;
                    value[2] = snap.raw >> 8;
                    value[3] = snap.raw & 0xFF;
                    value[4] = snap.min_raw >> 8;
                    value[5] = snap.min_raw & 0xFF;
                    value[6] = snap.max_raw >> 8;
                    value[7] = snap.max_raw & 0xFF;
                    value[8] = snap.span_assumed ? 0x01 : 0x00;
                    break;
                }

                default:
                    *command_id = id_unhandled;
                    break;
            }
            break;
        }

        case id_custom_save:
            magnetic_config_save();
            break;

        default:
            *command_id = id_unhandled;
            break;
    }
}
#endif // VIA_ENABLE
