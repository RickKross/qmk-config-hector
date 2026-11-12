// Magnetic switch settings: split-half sync, and — in VIA builds only —
// EEPROM persistence and the VIA v3 Custom UI.
//
// conf_rt (see matrix.c) drives analog key detection on *both* halves, so:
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

// VIA custom value ids, shared with via/hector.json
enum {
    id_rt_enabled = 1,
    id_rt_sensitivity,
    id_rt_actuation_percent,
};

// eeconfig_update_kb() word layout:
//   [31:24] magic / format version
//   [23:8]  rapid trigger sensitivity
//   [7]     rapid trigger enabled
//   [6:0]   static actuation point, percent
#define MAGNETIC_CONFIG_MAGIC 0x01

// split sync cadence, ms
#define MAGNETIC_SYNC_PERIOD 500 // re-push of an unchanged config
#define MAGNETIC_SYNC_RETRY 100  // backoff between failed attempts

static uint32_t magnetic_config_pack(void) {
    return ((uint32_t)MAGNETIC_CONFIG_MAGIC << 24)
         | ((uint32_t)conf_rt.sensitivity << 8)
         | ((uint32_t)(conf_rt.enabled ? 1 : 0) << 7)
         | (conf_rt.actuation_percent & 0x7F);
}

// Applies a packed config word, falling back to the config.h defaults for
// out-of-range fields. Resets rapid trigger tracking when anything actually
// changed, so a mode switch cannot leave keys stuck in a stale state.
static void magnetic_config_apply(uint32_t raw) {
    uint32_t before = magnetic_config_pack();

    uint8_t  percent     = raw & 0x7F;
    bool     enabled     = (raw >> 7) & 0x1;
    uint16_t sensitivity = (raw >> 8) & 0xFFFF;

    if (percent < ACTUATION_PERCENT_MIN || percent > ACTUATION_PERCENT_MAX) {
        percent = ACTUATION_PERCENT;
    }
    if (sensitivity < RT_SENSITIVITY_MIN || sensitivity > RT_SENSITIVITY_MAX) {
        sensitivity = RAPID_TRIGGER_SENSITIVITY;
    }

    conf_rt.actuation_percent = percent;
    conf_rt.enabled           = enabled;
    conf_rt.sensitivity       = sensitivity;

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
    if ((raw >> 24) != MAGNETIC_CONFIG_MAGIC) {
        // nothing usable stored yet (or an older layout) — factory defaults
        conf_rt.actuation_percent = ACTUATION_PERCENT;
        conf_rt.enabled           = RAPID_TRIGGER_ENABLED;
        conf_rt.sensitivity       = RAPID_TRIGGER_SENSITIVITY;
        magnetic_config_save();
        return;
    }
    magnetic_config_apply(raw);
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
// Wire widths per the VIA app: toggle and ranges with max <= 255 send one
// byte, ranges with max > 255 (the sensitivity slider) send two, big endian.

void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    uint8_t *command_id        = &(data[0]);
    uint8_t *channel_id        = &(data[1]);
    uint8_t *value_id_and_data = &(data[2]);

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
                    conf_rt.enabled = value[0];
                    break;

                case id_rt_sensitivity:
                    conf_rt.sensitivity = min(
                        max((uint16_t)((value[0] << 8) | value[1]), RT_SENSITIVITY_MIN),
                        RT_SENSITIVITY_MAX);
                    break;

                case id_rt_actuation_percent:
                    conf_rt.actuation_percent = min(max(value[0], ACTUATION_PERCENT_MIN), ACTUATION_PERCENT_MAX);
                    break;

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

                case id_rt_sensitivity:
                    value[0] = conf_rt.sensitivity >> 8;
                    value[1] = conf_rt.sensitivity & 0xFF;
                    break;

                case id_rt_actuation_percent:
                    value[0] = conf_rt.actuation_percent;
                    break;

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
