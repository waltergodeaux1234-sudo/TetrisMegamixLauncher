#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <gccore.h>
#include <wiiuse/wpad.h>
#include <fat.h>
#include <grrlib.h>
#include "config_data.h"
#include "font_ttf.h"

#define PRESET_PATH "sd:/TetrisMegaMix/last_choices.cfg"

static void ensure_dirs(void) {
    mkdir("sd:/riivolution", 0777);
    mkdir("sd:/riivolution/config", 0777);
    mkdir("sd:/TetrisMegaMix", 0777);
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

static void write_clean_xml(int *choices, int sd_save) {
    ensure_dirs();
    save_presets(choices, sd_save);
    remove("sd:/riivolution/config/STPE01.xml");
    remove("sd:/riivolution/config/STPP01.xml");

    FILE *f = fopen("sd:/riivolution/tetrismegamix.xml", "w");
    if (!f) return;

    fprintf(f, "<wiidisc version=\"1\">\n");
    fprintf(f, "  <id game=\"STPE\" />\n");
    fprintf(f, "  <options>\n");
    fprintf(f, "    <section name=\"Tetris Megamix\">\n");
    fprintf(f, "      <option name=\"Active Preset\" default=\"1\">\n");
    fprintf(f, "        <choice name=\"Enabled\"><patch id=\"megamix\" /></choice>\n");
    fprintf(f, "      </option>\n");
    fprintf(f, "    </section>\n");
    fprintf(f, "  </options>\n");
    fprintf(f, "  <patch id=\"megamix\">\n");
    if (sd_save) {
        fprintf(f, "    <savegame external=\"/TetrisMegaMix/save\" clone=\"false\" />\n");
    }
    for (int i = 0; i < NUM_CATS; i++) {
        if (cat_xml[i][choices[i]] && cat_xml[i][choices[i]][0] != '\0') {
            fprintf(f, "    %s\n", cat_xml[i][choices[i]]);
        }
    }
    fprintf(f, "  </patch>\n");
    fprintf(f, "</wiidisc>\n");
    fclose(f);
}

static int file_exists(const char *path) {
    struct stat st;
    return (stat(path, &st) == 0);
}

int main(void) {
    GRRLIB_Init();
    WPAD_Init();
    PAD_Init();
    fatInitDefault();
    ensure_dirs();

    GRRLIB_ttfFont *font = NULL;
    if (font_ttf_size > 0) {
        font = GRRLIB_LoadTTF(font_ttf, font_ttf_size);
    }

    int total_items = NUM_CATS + 3; // + Save Data + Save & Launch + Save & Exit
    int choices[16] = {0};
    int sd_save = 0;
    load_presets(choices, &sd_save);

    int selected = 0;
    int scroll = 0;
    const int visible = 9;
    int cloud_x = 0;
    int stick_cooldown = 0;

    while (1) {
        WPAD_ScanPads();
        PAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0);
        u16 gdown = PAD_ButtonsDown(0);
        s8 stick_y = PAD_StickY(0);
        s8 stick_x = PAD_StickX(0);

        if (stick_cooldown > 0) stick_cooldown--;

        int move_up = (down & WPAD_BUTTON_UP) || (gdown & PAD_BUTTON_UP);
        int move_down = (down & WPAD_BUTTON_DOWN) || (gdown & PAD_BUTTON_DOWN);
        int move_left = (down & WPAD_BUTTON_LEFT) || (down & WPAD_BUTTON_MINUS) || (gdown & PAD_BUTTON_LEFT);
        int move_right = (down & WPAD_BUTTON_RIGHT) || (down & WPAD_BUTTON_PLUS) || (gdown & PAD_BUTTON_RIGHT);
        int press_a = (down & WPAD_BUTTON_A) || (down & WPAD_BUTTON_2) || (gdown & PAD_BUTTON_A);
        int press_home = (down & WPAD_BUTTON_HOME) || (gdown & PAD_BUTTON_START);

        if (stick_cooldown == 0) {
            if (stick_y > 40) { move_up = 1; stick_cooldown = 10; }
            else if (stick_y < -40) { move_down = 1; stick_cooldown = 10; }
            else if (stick_x < -40) { move_left = 1; stick_cooldown = 10; }
            else if (stick_x > 40) { move_right = 1; stick_cooldown = 10; }
        }

        if (press_home) break;
        if (move_up) selected = (selected - 1 + total_items) % total_items;
        if (move_down) selected = (selected + 1) % total_items;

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
                // Safe exit back to HBC if RiftWii/Riivolution chainload isn't linked yet
                break;
            } else if (selected == NUM_CATS + 2) {
                write_clean_xml(choices, sd_save);
                break;
            }
        }

        if (selected < scroll) scroll = selected;
        if (selected >= scroll + visible) scroll = selected - visible + 1;

        GRRLIB_FillScreen(0x1E64E8FF);

        // Animated drifting pixel clouds
        cloud_x = (cloud_x + 1) % 740;
        int c1 = cloud_x - 100;
        int c2 = ((cloud_x + 320) % 740) - 100;
        GRRLIB_Rectangle(c1, 28, 80, 16, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c1 + 18, 18, 44, 12, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c2, 38, 96, 16, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c2 + 22, 28, 52, 12, 0xFFFFFFFF, true);

        for (int i = 0; i < visible; i++) {
            int idx = scroll + i;
            if (idx >= total_items) break;

            int y = 72 + (i * 42);
            u32 bg = (idx == selected) ? 0xE61C5DFF : 0x0A3AA8FF;
            GRRLIB_Rectangle(70, y, 500, 34, bg, true);
            if (idx == selected) {
                GRRLIB_Rectangle(66, y - 3, 508, 40, 0xFFFFFFFF, false);
            }

            char line[128];
            if (idx < NUM_CATS) {
                snprintf(line, sizeof(line), "%s: %s", cat_titles[idx], cat_names[idx][choices[idx]]);
            } else if (idx == NUM_CATS) {
                snprintf(line, sizeof(line), "SAVE DATA: %s", sd_save ? "SD CARD" : "WII DEFAULT");
            } else if (idx == NUM_CATS + 1) {
                if (file_exists("sd:/apps/RiftWii/boot.dol")) {
                    snprintf(line, sizeof(line), "SAVE & LAUNCH (RIFTWII)");
                } else if (file_exists("sd:/apps/riivolution/boot.dol")) {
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
    GRRLIB_Exit();
    return 0;
}
