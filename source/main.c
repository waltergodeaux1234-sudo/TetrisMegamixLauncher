#include <ogc/usbstorage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <gccore.h>
#include <wiiuse/wpad.h>
#include <fat.h>
#include <grrlib.h>
#include <unistd.h>
#include <sdcard/wiisd_io.h>
#include <asndlib.h>
#include <tremor/ivorbisfile.h>
#include "config_data.h"
#include "font_ttf.h"


#include <ogc/machine/processor.h>


typedef struct {
    u32 text_pos[7];
    u32 data_pos[11];
    u32 text_start[7];
    u32 data_start[11];
    u32 text_size[7];
    u32 data_size[11];
    u32 bss_start;
    u32 bss_size;
    u32 entry_point;
} dolheader;

static void stop_ogg_music(void);

static void start_ogg_music(const char *path);
static void stop_ogg_music(void);

static bool sd_inserted = true;

static void update_sd_status(int *has_music) {
    bool now = __io_wiisd.isInserted();
    if (sd_inserted && !now) {
        stop_ogg_music();
        fatUnmount("sd:");
    fatUnmount("usb:");
        sd_inserted = false;
        *has_music = 0;
    } else if (!sd_inserted && now) {
        if (fatMountSimple("sd", &__io_wiisd) || fatMountSimple("usb", &__io_usbstorage)) {
            sd_inserted = true;
            if (access("sd:/apps/TetrisMegamix/menu.ogg", R_OK) == 0) {
                start_ogg_music("sd:/apps/TetrisMegamix/menu.ogg");
                *has_music = 1;
            } else if (access("sd:/TetrisMegaMix/menu.ogg", R_OK) == 0) {
                start_ogg_music("sd:/TetrisMegaMix/menu.ogg");
                *has_music = 1;
            }
        }
    }
}

static void write_riftwii_autorun(void) {
    FILE *f = fopen("sd:/riftwii/autorun.txt", "w");
    if (f) {
        fprintf(f, "disc\nxml /riivolution/tetrismegamix.xml\nboot\n");
        fclose(f);
    }
}

static int chainload_dol(const char *path) {
    write_riftwii_autorun();
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < sizeof(dolheader) || size > 0x01800000) {
        fclose(f);
        return 0;
    }

    u8 *buf = (u8 *)0x92000000;
    if (fread(buf, 1, size, f) != size) {
        fclose(f);
        return 0;
    }
    fclose(f);

    dolheader *dol = (dolheader *)buf;
    void (*entry)(void) = (void (*)(void))dol->entry_point;

    stop_ogg_music();
    ASND_End();
    for (int r = 0; r < 4; r++) WPAD_Rumble(r, 0);
    VIDEO_SetBlack(TRUE); VIDEO_Flush(); VIDEO_WaitVSync();
    WPAD_Shutdown();
    GRRLIB_Exit();
    unsigned int level;
    _CPU_ISR_Disable(level);
    (void)level;

    SYS_ResetSystem(SYS_SHUTDOWN, 0, 0);

    for (int i = 0; i < 7; i++) {
        if (dol->text_size[i] && dol->text_start[i]) {
            memcpy((void *)dol->text_start[i], buf + dol->text_pos[i], dol->text_size[i]);
            DCFlushRange((void *)dol->text_start[i], dol->text_size[i]);
            ICInvalidateRange((void *)dol->text_start[i], dol->text_size[i]);
        }
    }
    for (int i = 0; i < 11; i++) {
        if (dol->data_size[i] && dol->data_start[i]) {
            memcpy((void *)dol->data_start[i], buf + dol->data_pos[i], dol->data_size[i]);
            DCFlushRange((void *)dol->data_start[i], dol->data_size[i]);
        }
    }
    if (dol->bss_size && dol->bss_start) {
        memset((void *)dol->bss_start, 0, dol->bss_size);
        DCFlushRange((void *)dol->bss_start, dol->bss_size);
    }

    WPAD_Shutdown();
    ASND_End();
    fatUnmount("sd:");
    __IOS_ShutdownSubsystems();
    _CPU_ISR_Disable(level);
    (void)level;
    entry();
    return 1;
}

#define PRESET_PATH "sd:/TetrisMegaMix/last_choices.cfg"
#define MUSIC_PATH  "sd:/TetrisMegaMix/menu.ogg"

typedef struct {
    float x, y, speed;
    int shape;
    u32 color;
} FallingBlock;

static const u32 BLOCK_COLORS[6] = {
    0x00FFFFFF, // I - Cyan
    0xA000F0FF, // T - Purple
    0xFFA500FF, // L - Orange
    0xFFFF00FF, // O - Yellow
    0x00FF00FF, // S - Green
    0xFF0044FF  // Z - Red/Pink
};

static void ensure_dirs(void) {
    mkdir("sd:/riivolution", 0777);
    mkdir("sd:/riivolution/config", 0777);
    mkdir("sd:/TetrisMegaMix", 0777);
}

static int file_exists(const char *path) {
    struct stat st;
    return (stat(path, &st) == 0);
}

static void load_presets(int *choices, int *sd_save) {
    FILE *f = fopen(PRESET_PATH, "r");
    if (!f) return;
    fscanf(f, "%d", sd_save);
    for (int i = 0; i < NUM_CATS; i++) {
        int val = 0;
        if (fscanf(f, "%d", &val) == 1 && val >= 0 && val < cat_counts[i]) {
            choices[i] = val;
        }
    }
    fclose(f);
}

static void save_presets(int *choices, int sd_save) {
    ensure_dirs();
    FILE *f = fopen(PRESET_PATH, "w");
    if (!f) return;
    fprintf(f, "%d", sd_save);
    for (int i = 0; i < NUM_CATS; i++) {
        fprintf(f, " %d", choices[i]);
    }
    fprintf(f, "\n");
    fclose(f);
}

static int is_ach_unlocked(void) {
    FILE *f = fopen("sd:/TetrisMegaMix/ach_unlocked.txt", "r");
    if (f) { fclose(f); return 1; }
    return 0;
}
static void set_ach_unlocked(void) {
    ensure_dirs();
    FILE *f = fopen("sd:/TetrisMegaMix/ach_unlocked.txt", "w");
    if (f) { fprintf(f, "1\n"); fclose(f); }
}

static void write_clean_xml(int *choices, int sd_save) {
    remove("sd:/riivolution/config/STPE01.xml");
    remove("sd:/riivolution/config/STPP01.xml");

    FILE *f = fopen("sd:/riivolution/tetrismegamix.xml", "w");
    if (!f) return;

    fprintf(f, "<wiidisc version=\"1\">\n");
    fprintf(f, "  <id game=\"STP\" />\n");
    fprintf(f, "  <options>\n");
    fprintf(f, "    <section name=\"Tetris Megamix\">\n");
    if (sd_save) {
        fprintf(f, "      <option name=\"SD Save\" default=\"1\">\n");
        fprintf(f, "        <choice name=\"Enabled\"><patch id=\"sd_save\" /></choice>\n");
        fprintf(f, "      </option>\n");
    }
    for (int i = 0; i < NUM_CATS; i++) {
        if (cat_xml[i][choices[i]] && cat_xml[i][choices[i]][0] != '\0') {
            fprintf(f, "      <option name=\"%s\" default=\"1\">\n", cat_titles[i]);
            fprintf(f, "        <choice name=\"%s\"><patch id=\"cat_%d\" /></choice>\n", cat_names[i][choices[i]], i);
            fprintf(f, "      </option>\n");
        }
    }
    fprintf(f, "    </section>\n");
    fprintf(f, "  </options>\n");
    if (sd_save) {
        fprintf(f, "  <patch id=\"sd_save\">\n");
        fprintf(f, "    <savegame external=\"/TetrisMegaMix/save\" clone=\"false\" />\n");
        fprintf(f, "  </patch>\n");
    }
    for (int i = 0; i < NUM_CATS; i++) {
        if (cat_xml[i][choices[i]] && cat_xml[i][choices[i]][0] != '\0') {
            const char *entry = cat_xml[i][choices[i]];
            const char *start = strchr(entry, '>');
            const char *end = strstr(entry, "</patch>");
            fprintf(f, "  <patch id=\"cat_%d\">\n", i);
            if (start && end && end > start + 1) {
                fprintf(f, "    %.*s\n", (int)(end - (start + 1)), start + 1);
            } else {
                fprintf(f, "    %s\n", entry);
            }
            fprintf(f, "  </patch>\n");
        }
    }
    fprintf(f, "</wiidisc>\n");
    fclose(f);
}

static void draw_mini_block(int x, int y, int shape, u32 color) {
    int s = 10;
    u32 alpha_col = (color & 0xFFFFFF00) | 0x88;
    switch (shape) {
        case 0: // I
            GRRLIB_Rectangle(x, y, s*4, s, alpha_col, true);
            break;
        case 1: // T
            GRRLIB_Rectangle(x+s, y, s, s, alpha_col, true);
            GRRLIB_Rectangle(x, y+s, s*3, s, alpha_col, true);
            break;
        case 2: // L
            GRRLIB_Rectangle(x, y, s, s*3, alpha_col, true);
            GRRLIB_Rectangle(x+s, y+s*2, s, s, alpha_col, true);
            break;
        case 3: // O
            GRRLIB_Rectangle(x, y, s*2, s*2, alpha_col, true);
            break;
        case 4: // S
            GRRLIB_Rectangle(x+s, y, s*2, s, alpha_col, true);
            GRRLIB_Rectangle(x, y+s, s*2, s, alpha_col, true);
            break;
        default: // Z
            GRRLIB_Rectangle(x, y, s*2, s, alpha_col, true);
            GRRLIB_Rectangle(x+s, y+s, s*2, s, alpha_col, true);
            break;
    }
}

static u32 hue_to_rgba(int hue) {
    int h = hue % 360;
    int sector = h / 60;
    int f = (h % 60) * 255 / 60;
    int q = 255 - f;
    int r = 0, g = 0, b = 0;
    switch (sector) {
        case 0: r = 255; g = f;   b = 0;   break;
        case 1: r = q;   g = 255; b = 0;   break;
        case 2: r = 0;   g = 255; b = f;   break;
        case 3: r = 0;   g = q;   b = 255; break;
        case 4: r = f;   g = 0;   b = 255; break;
        case 5: r = 255; g = 0;   b = q;   break;
    }
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | 0xFF;
}


static OggVorbis_File g_vf;
static int g_ogg_open = 0;
static volatile int g_menu_music_on = 1;
static volatile int g_ogg_stop = 0;
static lwp_t g_ogg_thread = LWP_THREAD_NULL;
static u8 g_ogg_stack[16384] __attribute__((aligned(32)));
static s16 g_ogg_buf[2][4096] __attribute__((aligned(32)));

static void *ogg_thread_func(void *arg) {
    (void)arg;
    int buf_idx = 0;
    int section = 0;
    while (!g_ogg_stop && g_ogg_open) {
        if (ASND_StatusVoice(0) == SND_UNUSED || ASND_StatusVoice(0) == SND_WAITING) {
            long total = 0;
            char *dst = (char *)g_ogg_buf[buf_idx];
            while (total < (long)sizeof(g_ogg_buf[buf_idx]) && !g_ogg_stop) {
                long r = ov_read(&g_vf, dst + total, (int)(sizeof(g_ogg_buf[buf_idx]) - total), &section);
                if (r == 0) {
                    ov_raw_seek(&g_vf, 0);
                } else if (r < 0) {
                    break;
                } else {
                    total += r;
                }
            }
            if (total > 0 && !g_ogg_stop) {
                vorbis_info *vi = ov_info(&g_vf, -1);
                int rate = vi ? (int)vi->rate : 48000;
                int fmt = (vi && vi->channels == 1) ? VOICE_MONO_16BIT : VOICE_STEREO_16BIT;
                DCFlushRange(g_ogg_buf[buf_idx], total);
                int vol = g_menu_music_on ? 255 : 0; ASND_SetVoice(0, fmt, rate, 0, g_ogg_buf[buf_idx], (int)total, vol, vol, NULL);
                buf_idx ^= 1;
            }
        } else {
            usleep(2000);
        }
    }
    return NULL;
}

static void start_ogg_music(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    if (ov_open(fp, &g_vf, NULL, 0) < 0) {
        fclose(fp);
        return;
    }
    g_ogg_open = 1;
    g_ogg_stop = 0;
    LWP_CreateThread(&g_ogg_thread, ogg_thread_func, NULL, g_ogg_stack, sizeof(g_ogg_stack), 64);
}

static void stop_ogg_music(void) {
    if (!g_ogg_open) return;
    g_ogg_stop = 1;
    if (g_ogg_thread != LWP_THREAD_NULL) {
        LWP_JoinThread(g_ogg_thread, NULL);
        g_ogg_thread = LWP_THREAD_NULL;
    }
    ASND_StopVoice(0);
    ov_clear(&g_vf);
    g_ogg_open = 0;
}

int main(void) {
    srand((unsigned int)time(NULL));
    GRRLIB_Init();
    WPAD_Init();
    PAD_Init();
    fatInitDefault();
    ASND_Init();
    ASND_Pause(0);
    ensure_dirs();

    GRRLIB_ttfFont *font = NULL;
    if (font_ttf_size > 0) {
        font = GRRLIB_LoadTTF(font_ttf, font_ttf_size);
    }

    int total_items = NUM_CATS + 3; // + Save Data + Save & Launch + Save & Exit
    int choices[16] = {0};
    int sd_save = 0;
    load_presets(choices, &sd_save); if (is_ach_unlocked()) choices[6] = 1;

    int has_app_music = file_exists("sd:/apps/TetrisMegamix/menu.ogg");
    int has_music = has_app_music || file_exists(MUSIC_PATH);
    if (has_app_music) {
        start_ogg_music("sd:/apps/TetrisMegamix/menu.ogg");
    } else if (has_music) {
        start_ogg_music(MUSIC_PATH);
    }
    int has_riftwii = file_exists("sd:/apps/RiftWii/boot.dol");
    int has_riivo = file_exists("sd:/apps/riivolution/boot.dol");

    FallingBlock blocks[10];
    for (int i = 0; i < 10; i++) {
        blocks[i].x = (float)(rand() % 600);
        blocks[i].y = (float)(rand() % 480);
        blocks[i].speed = 0.6f + (float)(rand() % 10) * 0.1f;
        blocks[i].shape = rand() % 6;
        blocks[i].color = BLOCK_COLORS[blocks[i].shape];
    }

    // Konami Code: U U D D L R L R B A
    const int konami[11] = {1, 1, 2, 2, 3, 4, 3, 4, 5, 6, 7};
    int k_pos = 0;
    int party_mode = 0;
    int frame = 0;
    int toast_timer = 0;
    int rumble_timer = 0;
    char toast_msg[64] = "";

    int selected = 0;
    int scroll = 0;
    const int visible = 9;
    int cloud_x = 0;
    int stick_cooldown = 0;

    while (1) {
        frame++;
        WPAD_ScanPads();
        update_sd_status(&has_music);
        PAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0) | WPAD_ButtonsDown(1) | WPAD_ButtonsDown(2) | WPAD_ButtonsDown(3);
        u16 gdown = PAD_ButtonsDown(0);
        s8 stick_y = PAD_StickY(0);
        s8 stick_x = PAD_StickX(0);

        if (stick_cooldown > 0) stick_cooldown--;
        if (toast_timer > 0) toast_timer--;

        int move_up    = (down & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP))       || (gdown & PAD_BUTTON_UP);
        int move_down  = (down & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN))   || (gdown & PAD_BUTTON_DOWN);
        int move_left  = (down & (WPAD_BUTTON_LEFT | WPAD_BUTTON_MINUS | WPAD_CLASSIC_BUTTON_LEFT))   || (gdown & PAD_BUTTON_LEFT);
        int move_right = (down & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT))  || (gdown & PAD_BUTTON_RIGHT);
        int press_a    = (down & (WPAD_BUTTON_A | WPAD_BUTTON_2 | WPAD_CLASSIC_BUTTON_A)) || (gdown & PAD_BUTTON_A);
        int press_b    = (down & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) || (gdown & PAD_BUTTON_B);
        int press_rand = (down & (WPAD_BUTTON_1 | WPAD_CLASSIC_BUTTON_X)) || (gdown & PAD_BUTTON_X);
        int press_home = (down & (WPAD_BUTTON_HOME | WPAD_CLASSIC_BUTTON_HOME));

        if (stick_cooldown == 0) {
            if (stick_y > 40)       { move_up = 1; stick_cooldown = 10; }
            else if (stick_y < -40) { move_down = 1; stick_cooldown = 10; }
            else if (stick_x < -40) { move_left = 1; stick_cooldown = 10; }
            else if (stick_x > 40)  { move_right = 1; stick_cooldown = 10; }
        }

        // Check Konami Code sequence
        int k_in = 0;
        if ((down & WPAD_BUTTON_PLUS) || (gdown & PAD_BUTTON_START)) k_in = 7;
        else if (move_up) k_in = 1;
        else if (move_down) k_in = 2;
        else if (move_left) k_in = 3;
        else if (move_right) k_in = 4;
        else if (press_b) k_in = 5;
        else if (press_a) k_in = 6;
        if (k_in != 0) {
            if (k_in == konami[k_pos]) {
                k_pos++;
                if (k_pos == 11) {
                    choices[6] = 1; set_ach_unlocked(); save_presets(choices, sd_save);
                                            k_pos = 0;
                    snprintf(toast_msg, sizeof(toast_msg), "100% ACHIEVEMENTS UNLOCKED!");
                    toast_timer = 120;
                }
            } else {
                k_pos = (k_in == konami[0]) ? 1 : 0;
            }
        }

        if (press_home) break;
        if (move_up)   selected = (selected - 1 + total_items) % total_items;
        if (move_down) selected = (selected + 1) % total_items;

        if (press_rand) {
            for (int i = 0; i < NUM_CATS; i++) {
                if (cat_counts[i] > 0) choices[i] = rand() % cat_counts[i];
            }
            snprintf(toast_msg, sizeof(toast_msg), "RANDOMIZED MIX!");
            toast_timer = 90;
        } else if (press_b) {
            for (int i = 0; i < NUM_CATS; i++) choices[i] = 0; if (is_ach_unlocked()) choices[6] = 1;
            sd_save = 0;
            snprintf(toast_msg, sizeof(toast_msg), "RESET TO DEFAULTS");
            toast_timer = 90;
        }

        if (rumble_timer > 0) {
            rumble_timer--;
            if (rumble_timer == 0) WPAD_Rumble(0, 0);
        }
        if (move_up || move_down || move_left || move_right || press_rand || press_b) {
            WPAD_Rumble(0, 1);
            rumble_timer = 4;
        }
        if (selected == 6 && !is_ach_unlocked()) selected = move_up ? 5 : 7;
        if (move_left) {
            if (selected < NUM_CATS) {
                choices[selected] = (choices[selected] - 1 + cat_counts[selected]) % cat_counts[selected];
            } else if (selected == NUM_CATS) {
                sd_save = !sd_save;
            }
        }
        if (move_right) {
            if (selected < NUM_CATS) {
                choices[selected] = (choices[selected] + 1) % cat_counts[selected];
            } else if (selected == NUM_CATS) {
                sd_save = !sd_save;
            }
        }
        if (press_a) {
            if (selected < NUM_CATS) {
                choices[selected] = (choices[selected] + 1) % cat_counts[selected];
            } else if (selected == NUM_CATS) {
                sd_save = !sd_save;
            } else if (selected == NUM_CATS + 1) {
                write_clean_xml(choices, sd_save);
                            if (has_riftwii) {
                    chainload_dol("sd:/apps/RiftWii/boot.dol");
                } else if (has_riivo) {
                    chainload_dol("sd:/apps/riivolution/boot.dol");
                } else {
                    snprintf(toast_msg, sizeof(toast_msg), "RiftWii/Riivolution not found!");
                    toast_timer = 180;
                }
                break;
            } else if (selected == NUM_CATS + 2) {
                write_clean_xml(choices, sd_save);
                break;
            }
        }

        if (selected < scroll) scroll = selected;
        if (selected >= scroll + visible) scroll = selected - visible + 1;

        u32 bg_palette[6] = {0x1E64E8FF, 0x0B132BFF, 0x2D1B4EFF, 0x0F3D3EFF, 0x4A1C40FF, 0x111111FF};
        g_menu_music_on = (choices[10] == 0);
        u32 sky = party_mode ? hue_to_rgba(frame * 2) : bg_palette[choices[9] % 6];
        GRRLIB_FillScreen(sky);

        // Drifting pixel clouds
        cloud_x = (cloud_x + 1) % 740;
        int c1 = cloud_x - 100;
        int c2 = ((cloud_x + 320) % 740) - 100;
        GRRLIB_Rectangle(c1, 24, 80, 16, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c1 + 18, 14, 44, 12, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c2, 34, 96, 16, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c2 + 22, 24, 52, 12, 0xFFFFFFFF, true);

        // Falling background Tetris blocks
        float speed_mult = party_mode ? 2.4f : (0.6f + (float)choices[8] * 0.5f);
        for (int i = 0; i < 10; i++) {
            blocks[i].y += blocks[i].speed * speed_mult;
            if (blocks[i].y > 500.0f) {
                blocks[i].y = -40.0f;
                blocks[i].x = (float)(rand() % 600);
                blocks[i].shape = rand() % 6;
                blocks[i].color = BLOCK_COLORS[blocks[i].shape];
            }
            draw_mini_block((int)blocks[i].x, (int)blocks[i].y, blocks[i].shape, blocks[i].color);
        }

        // Top status badge
        if (font != NULL) {
            char status[64];
            snprintf(status, sizeof(status), "SD: OK");
            GRRLIB_PrintfTTF(430, 14, font, status, 14, 0xFFFFFFCC);
            if (toast_timer > 0) {
                GRRLIB_PrintfTTF(24, 14, font, toast_msg, 16, 0xFFFF00FF);
            } else { GRRLIB_PrintfTTF(24, 14, font, "by waltergodeaux1234", 14, 0xFFFFFFCC); }
        }

        for (int i = 0; i < visible; i++) {
            int idx = scroll + i;
            if (idx >= total_items) break;

            int y = 64 + (i * 42);
            u32 bg = (idx == selected) ? 0xE61C5DFF : 0x0A3AA8DD;
            GRRLIB_Rectangle(70, y, 500, 34, bg, true);
            if (idx == selected) {
                GRRLIB_Rectangle(66, y - 3, 508, 40, 0xFFFFFFFF, false);
            }

            char line[128];
            if (idx == 6) continue;
            if (idx < NUM_CATS) {
                snprintf(line, sizeof(line), "%s: %s", cat_titles[idx], cat_names[idx][choices[idx]]);
            } else if (idx == NUM_CATS) {
                snprintf(line, sizeof(line), "SAVE DATA: %s", sd_save ? "SD CARD" : "WII DEFAULT");
            } else if (idx == NUM_CATS + 1) {
                if (has_riftwii) {
                    snprintf(line, sizeof(line), "SAVE & LAUNCH (RIFTWII)");
                } else if (has_riivo) {
                    snprintf(line, sizeof(line), "SAVE & LAUNCH (RIIVOLUTION)");
                } else {
                    snprintf(line, sizeof(line), "SAVE & EXIT (NO LOADER FOUND)");
                }
            } else {
                snprintf(line, sizeof(line), "SAVE & EXIT TO HBC");
            }

            if (font != NULL) {
                GRRLIB_PrintfTTF(86, y + 7, font, line, 18, 0xFFFFFFFF);
            }
        }

        GRRLIB_Render();
    }

    if (font != NULL) GRRLIB_FreeTTF(font);
    stop_ogg_music();
    ASND_End();
    GRRLIB_Exit();
    return 0;
}
