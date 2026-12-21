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

static void ensure_dirs(void) {
    mkdir("sd:/riivolution", 0777);
    mkdir("sd:/riivolution/config", 0777);
    mkdir("sd:/TetrisMegaMix", 0777);
}

static void write_clean_xml(int *choices, int sd_save) {
    ensure_dirs();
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

    int total_items = NUM_CATS + 2; // + Save Data + Save & Exit
    int choices[16] = {0};
    int sd_save = 0;
    int selected = 0;
    int scroll = 0;
    const int visible = 8;
    int cloud_x = 0;

    while (1) {
        WPAD_ScanPads();
        PAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0);
        u16 gdown = PAD_ButtonsDown(0);

        if ((down & WPAD_BUTTON_HOME) || (gdown & PAD_BUTTON_START)) break;
        if ((down & WPAD_BUTTON_UP) || (gdown & PAD_BUTTON_UP)) {
            selected = (selected - 1 + total_items) % total_items;
        }
        if ((down & WPAD_BUTTON_DOWN) || (gdown & PAD_BUTTON_DOWN)) {
            selected = (selected + 1) % total_items;
        }
        if ((down & WPAD_BUTTON_LEFT) || (gdown & PAD_BUTTON_LEFT)) {
            if (selected < NUM_CATS) {
                choices[selected] = (choices[selected] - 1 + cat_counts[selected]) % cat_counts[selected];
            } else if (selected == NUM_CATS) {
                sd_save = !sd_save;
            }
        }
        if ((down & WPAD_BUTTON_RIGHT) || (gdown & PAD_BUTTON_RIGHT)) {
            if (selected < NUM_CATS) {
                choices[selected] = (choices[selected] + 1) % cat_counts[selected];
            } else if (selected == NUM_CATS) {
                sd_save = !sd_save;
            }
        }
        if ((down & WPAD_BUTTON_A) || (gdown & PAD_BUTTON_A)) {
            if (selected < NUM_CATS) {
                choices[selected] = (choices[selected] + 1) % cat_counts[selected];
            } else if (selected == NUM_CATS) {
                sd_save = !sd_save;
            } else if (selected == NUM_CATS + 1) {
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
        GRRLIB_Rectangle(c1, 48, 80, 18, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c1 + 18, 36, 44, 14, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c2, 62, 96, 18, 0xFFFFFFFF, true);
        GRRLIB_Rectangle(c2 + 22, 50, 52, 14, 0xFFFFFFFF, true);

        for (int i = 0; i < visible; i++) {
            int idx = scroll + i;
            if (idx >= total_items) break;

            int y = 92 + (i * 46);
            u32 bg = (idx == selected) ? 0xE61C5DFF : 0x0A3AA8FF;
            GRRLIB_Rectangle(70, y, 500, 38, bg, true);
            if (idx == selected) {
                GRRLIB_Rectangle(66, y - 3, 508, 44, 0xFFFFFFFF, false);
            }

            char line[128];
            if (idx < NUM_CATS) {
                snprintf(line, sizeof(line), "%s: %s", cat_titles[idx], cat_names[idx][choices[idx]]);
            } else if (idx == NUM_CATS) {
                snprintf(line, sizeof(line), "SAVE DATA: %s", sd_save ? "SD CARD" : "WII DEFAULT");
            } else {
                snprintf(line, sizeof(line), "SAVE & EXIT TO HBC");
            }

            if (font != NULL) {
                GRRLIB_PrintfTTF(86, y + 8, font, line, 20, 0xFFFFFFFF);
            }
        }

        GRRLIB_Render();
    }

    if (font != NULL) GRRLIB_FreeTTF(font);
    GRRLIB_Exit();
    return 0;
}
