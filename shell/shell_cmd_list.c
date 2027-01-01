/*
 * MIT License
 *
 * Copyright (c) 2023 Edward Shin
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "shell_cmd_list.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem.h"
#include "movement.h"
#include "movement_defaults.h"
#include "watch.h"
#include "delay.h"
#ifdef PHASE_ENGINE_ENABLED
#include "psg_tones.h"
#endif

static int help_cmd(int argc, char *argv[]);
static int flash_cmd(int argc, char *argv[]);
static int stress_cmd(int argc, char *argv[]);
static int cfg_cmd(int argc, char *argv[]);
static int info_cmd(int argc, char *argv[]);
static int symp_cmd(int argc, char *argv[]);
static int tone_cmd(int argc, char *argv[]);

shell_command_t g_shell_commands[] = {
    {
        .name = "?",
        .help = "print command list",
        .min_args = 0,
        .max_args = 0,
        .cb = help_cmd,
    },
    {
        .name = "help",
        .help = "print command list",
        .min_args = 0,
        .max_args = 0,
        .cb = help_cmd,
    },
    {
        .name = "flash",
        .help = "reboot to UF2 bootloader",
        .min_args = 0,
        .max_args = 0,
        .cb = flash_cmd,
    },
    {
        .name = "ls",
        .help = "usage: ls [PATH]",
        .min_args = 0,
        .max_args = 1,
        .cb = filesystem_cmd_ls,
    },
    {
        .name = "cat",
        .help = "usage: cat <PATH>",
        .min_args = 1,
        .max_args = 1,
        .cb = filesystem_cmd_cat,
    },
    {
        .name = "b64encode",
        .help = "usage: b64encode <PATH>",
        .min_args = 1,
        .max_args = 1,
        .cb = filesystem_cmd_b64encode,
    },
    {
        .name = "df",
        .help = "print filesystem free space",
        .min_args = 0,
        .max_args = 0,
        .cb = filesystem_cmd_df,
    },
    {
        .name = "rm",
        .help = "usage: rm [PATH]",
        .min_args = 1,
        .max_args = 1,
        .cb = filesystem_cmd_rm,
    },
    {
        .name = "format",
        .help = "usage: format YES",
        .min_args = 1,
        .max_args = 1,
        .cb = filesystem_cmd_format,
    },
    {
        .name = "echo",
        .help = "usage: echo TEXT {>,>>} FILE",
        .min_args = 3,
        .max_args = 3,
        .cb = filesystem_cmd_echo,
    },
    {
        .name = "stress",
        .help = "test CDC write; usage: stress [LEN] [DELAY_MS]",
        .min_args = 0,
        .max_args = 2,
        .cb = stress_cmd,
    },
    {
        .name = "cfg",
        .help = "print or apply Unified Comms TLV config; usage: cfg [HEX]",
        .min_args = 0,
        .max_args = 1,
        .cb = cfg_cmd,
    },
    {
        .name = "info",
        .help = "print watch hardware, capability manifest, and live status",
        .min_args = 0,
        .max_args = 0,
        .cb = info_cmd,
    },
    {
        .name = "symp",
        .help = "print Breguet Sympathique auto-regulation telemetry and sync history",
        .min_args = 0,
        .max_args = 0,
        .cb = symp_cmd,
    },
    {
        .name = "tone",
        .help = "audition chime/alarm/motif; usage: tone <hr|dawn|noon|dusk|whisper|alarm|smart|chime|0..3>",
        .min_args = 1,
        .max_args = 1,
        .cb = tone_cmd,
    },
};

const size_t g_num_shell_commands = sizeof(g_shell_commands) / sizeof(shell_command_t);

static int help_cmd(int argc, char *argv[]) {
    (void) argc;
    (void) argv;

    printf("Command List:\r\n");
    for (size_t i = 0; i < g_num_shell_commands; i++) {
        printf(" %s\t%s\r\n",
                g_shell_commands[i].name,
                (g_shell_commands[i].help) ? g_shell_commands[i].help : ""
        );
    }

    return 0;
}

static int flash_cmd(int argc, char *argv[]) {
    (void) argc;
    (void) argv;

    watch_reset_to_bootloader();
    return 0;
}

#define STRESS_CMD_MAX_LEN  (512)
static int stress_cmd(int argc, char *argv[]) {
    char test_str[STRESS_CMD_MAX_LEN+1] = {0};

    int max_len = 512;
    int delay = 0;

    if (argc >= 2) {
        if ((max_len = atoi(argv[1])) == 0) {
            return -1;
        }
        if (max_len > 512) {
            return -1;
        }
    }

    if (argc >= 3) {
        delay = atoi(argv[2]);
    }

    for (int i = 0; i < max_len; i++) {
        snprintf(&test_str[i], 2, "%u", (i+1)%10);
        printf("%u:\t%s\r\n", (i+1), test_str);
        if (delay > 0) {
            delay_ms(delay);
        }
    }

    return 0;
}

static int _hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int cfg_cmd(int argc, char *argv[]) {
    if (argc < 2) {
        movement_env_config_t cfg;
        movement_get_env_config(&cfg);
        printf("utc=%lu utz=%u lat=%d lon=%d decl=%d lti=%u rng=%u stn=%s ah=%u-%u flags=0x%02x\r\n",
               (unsigned long)movement_get_utc_timestamp(),
               (unsigned)cfg.timezone_index,
               (int)cfg.latitude,
               (int)cfg.longitude,
               (int)cfg.mag_declination_deg10,
               (unsigned)cfg.lunitidal_min,
               (unsigned)cfg.tide_range_dm,
               cfg.tide_station,
               (unsigned)cfg.active_start_qh,
               (unsigned)cfg.active_end_qh,
               (unsigned)cfg.flags);
        return 0;
    }

    const char *hex = argv[1];
    size_t hex_len = strlen(hex);
    if (hex_len < 4 || (hex_len & 1u) != 0 || hex_len > 122) {
        printf("ERR len\r\n");
        return -1;
    }

    uint8_t buf[61];
    uint8_t nbytes = (uint8_t)(hex_len / 2);
    for (uint8_t i = 0; i < nbytes; i++) {
        int hi = _hex_nibble(hex[i * 2]);
        int lo = _hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            printf("ERR hex\r\n");
            return -1;
        }
        buf[i] = (uint8_t)((hi << 4) | lo);
    }

    if (movement_apply_config_tlv(buf, nbytes)) {
        printf("OK\r\n");
        return 0;
    }

    printf("ERR tlv\r\n");
    return -1;
}

static int info_cmd(int argc, char *argv[]) {
    (void) argc;
    (void) argv;
    movement_env_config_t cfg;
    movement_get_env_config(&cfg);

    uint32_t caps = (uint32_t)MOVEMENT_BUILD_CAPS;
#ifdef HAS_IR_SENSOR
    caps |= (1UL << 0);   // CAP_OPTICAL_RX
#endif
#ifdef PHASE_ENGINE_ENABLED
    caps |= (1UL << 1);   // CAP_PHASE_ENGINE
#endif
#ifdef SMOOTH_LED_FADE
    caps |= (1UL << 16);  // CAP_SMOOTH_LED
#endif
#ifdef MOVEMENT_LOW_ENERGY_MODE_FORBIDDEN
    caps |= (1UL << 17);  // CAP_NOSLEEP
#endif
    bool custom_lcd = (watch_get_lcd_type() == WATCH_LCD_TYPE_CUSTOM);
    if (custom_lcd) caps |= (1UL << 18); // CAP_CUSTOM_LCD
    caps |= (1UL << 5);   // CAP_SYMPATHIQUE
    caps |= (1UL << 14);  // CAP_CHIME_GATE
    caps |= (1UL << 15);  // CAP_NO_SWEEP

    movement_symp_state_t symp;
    movement_get_symp_state(&symp);
    int32_t base_cppm = movement_symp_q8_to_cppm(symp.base_q8);
    int16_t hw_fc = movement_symp_get_hw_corr();

    printf("v=1 preset=%s board=%s lcd=%s caps=%08lx faces=%u vcc=%u fc=%d base=%ld scnt=%u "
           "utc=%lu utz=%u lat=%d lon=%d decl=%d lti=%u rng=%u stn=%s ah=%u-%u flags=0x%02x chime=%u qhw=%u\r\n",
           MOVEMENT_BUILD_PRESET,
           MOVEMENT_BUILD_BOARD,
           custom_lcd ? "custom" : "classic",
           (unsigned long)caps,
           (unsigned)movement_get_num_faces(),
           (unsigned)watch_get_vcc_voltage(),
           (int)hw_fc,
           (long)base_cppm,
           (unsigned)symp.sync_count,
           (unsigned long)movement_get_utc_timestamp(),
           (unsigned)cfg.timezone_index,
           (int)cfg.latitude,
           (int)cfg.longitude,
           (int)cfg.mag_declination_deg10,
           (unsigned)cfg.lunitidal_min,
           (unsigned)cfg.tide_range_dm,
           cfg.tide_station,
           (unsigned)cfg.active_start_qh,
           (unsigned)cfg.active_end_qh,
           (unsigned)cfg.flags,
           movement_is_chime_enabled() ? 1u : 0u,
           movement_is_quiet_hours_whisper_enabled() ? 1u : 0u);
    return 0;
}

static int symp_cmd(int argc, char *argv[]) {
    (void) argc;
    (void) argv;
    movement_symp_state_t symp;
    movement_get_symp_state(&symp);
    int32_t base_cppm = movement_symp_q8_to_cppm(symp.base_q8);
    int32_t thm_cppm = movement_symp_q8_to_cppm(movement_symp_get_thermal_q8());
    int16_t hw_fc = movement_symp_get_hw_corr();
    uint8_t dirty = movement_get_reserved().bit.symp_manual_dirty ? 1u : 0u;

    printf("symp mode=%u base=%ld thm=%ld hw=%d cnt=%u dirty=%u anc=%lu hist=",
           (unsigned)symp.mode,
           (long)base_cppm,
           (long)thm_cppm,
           (int)hw_fc,
           (unsigned)symp.sync_count,
           (unsigned)dirty,
           (unsigned long)symp.anchor_utc);

    if (symp.hist_count == 0) {
        printf("none");
    } else {
        uint8_t start = (symp.hist_count < MOVEMENT_SYMP_HIST_MAX)
            ? 0u
            : symp.hist_head;
        for (uint8_t i = 0; i < symp.hist_count && i < MOVEMENT_SYMP_HIST_MAX; i++) {
            uint8_t idx = (uint8_t)((start + i) % MOVEMENT_SYMP_HIST_MAX);
            const uint8_t *p = (const uint8_t *)&symp.hist[idx];
            for (size_t b = 0; b < sizeof(movement_symp_hist_entry_t); b++) {
                printf("%02x", (unsigned)p[b]);
            }
        }
    }
    printf("\r\n");
    return 0;
}

static int tone_cmd(int argc, char *argv[]) {
    if (argc < 2) {
        printf("usage: tone <hr|dawn|noon|dusk|whisper|alarm|smart|chime|0|1|2|3>\r\n");
        return -1;
    }
    if (strcmp(argv[1], "chime") == 0) {
        movement_play_signal();
        printf("OK chime\r\n");
        return 0;
    }
    if (strcmp(argv[1], "whisper") == 0) {
        movement_play_signal_at_volume(10, WATCH_BUZZER_VOLUME_WHISPER);
        printf("OK whisper (2%%)\r\n");
        return 0;
    }
    if (strcmp(argv[1], "alarm") == 0) {
        movement_play_alarm();
        printf("OK alarm\r\n");
        return 0;
    }
    if (strcmp(argv[1], "smart") == 0) {
        movement_play_smart_alarm();
        printf("OK smart alarm\r\n");
        return 0;
    }
    if (strcmp(argv[1], "hr") == 0) {
        movement_play_signal_for_hour(10);
        printf("OK sonnerie hr (10:00)\r\n");
        return 0;
    }
    if (strcmp(argv[1], "dawn") == 0) {
        movement_play_signal_for_hour(6);
        printf("OK sonnerie dawn (06:00)\r\n");
        return 0;
    }
    if (strcmp(argv[1], "noon") == 0) {
        movement_play_signal_for_hour(12);
        printf("OK sonnerie noon (12:00)\r\n");
        return 0;
    }
    if (strcmp(argv[1], "dusk") == 0) {
        movement_play_signal_for_hour(18);
        printf("OK sonnerie dusk (18:00)\r\n");
        return 0;
    }
    int z = atoi(argv[1]);
    if (z < 0 || z > 3) {
        printf("ERR zone 0..3\r\n");
        return -1;
    }
#ifdef PHASE_ENGINE_ENABLED
    psg_phase_ji_play((uint8_t)z, WATCH_BUZZER_VOLUME_LOUD, NULL);
    printf("OK ji zone=%d\r\n", z);
    return 0;
#else
    movement_play_signal();
    printf("OK signal (PE off)\r\n");
    return 0;
#endif
}
