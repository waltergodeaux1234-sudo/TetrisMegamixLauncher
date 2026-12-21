#include <grrlib.h>
#include <fat.h>
#include <wiiuse/wpad.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static void write_clean_xml(int title_choice) {
    FILE *f = fopen("sd:/riivolution/tetrismegamix.xml", "w");
    if (!f) return;

    fprintf(f, "<wiidisc version=\"1\" root=\"/\">\n");
    fprintf(f, "  <id game=\"STEE\" region=\"E\" />\n");
    fprintf(f, "  <options>\n");
    fprintf(f, "    <section name=\"Tetris Party Deluxe Megamix\">\n");
    fprintf(f, "      <option name=\"Title Screen\" default=\"1\">\n");
    fprintf(f, "        <choice name=\"Active\"><patch id=\"megamix_title\" /></choice>\n");
    fprintf(f, "      </option>\n");
    fprintf(f, "    </section>\n");
    fprintf(f, "  </options>\n");
    fprintf(f, "  <patch id=\"megamix_title\">\n");
    remove("sd:/riivolution/config/STPE01.xml");
    remove("sd:/riivolution/config/STPP01.xml");
    if (title_choice == 1) {
        fprintf(f, "    <file external=\"/TetrisMegaMix/pp_ptitle_crimson__title_title.arc\" disc=\"/title/title.arc\" />\n");
    }
    fprintf(f, "  </patch>\n");
    fprintf(f, "</wiidisc>\n");
    fclose(f);
}

#include "font5x7.h"
static int fi(char c){if(c>='a'&&c<='z')c-=32;if(c==' ')return 0;if(c>='A'&&c<='Z')return 1+c-'A';if(c>='0'&&c<='9')return 27+c-'0';return c==':'?37:c=='&'?38:c=='-'?39:c=='/'?40:0;}
static void draw_text(float x,float y,const char*t,float k,u32 col){for(;*t;x+=6*k){int i=fi(*t++);for(int c=0;c<5;c++)for(int r=0;r<7;r++)if(FONT5X7[i][c]&(1<<r))GRRLIB_Rectangle(x+c*k,y+r*k,k,k,col,1);}}
static int has_riivo(void){FILE*f=fopen("sd:/apps/riivolution/boot.dol","rb");if(!f)return 0;fclose(f);return 1;}
static void draw_cloud(float x, float y) {
    u32 white = 0xFFFFFFE8;
    GRRLIB_Rectangle(x,      y + 10, 90, 24, white, true);
    GRRLIB_Rectangle(x + 16, y,      54, 18, white, true);
    GRRLIB_Rectangle(x + 30, y - 8,  28, 12, white, true);
}

int main(int argc, char **argv) {
    GRRLIB_Init();
    WPAD_Init();
    fatInitDefault();

    int cursor = 0;
    int title_choice = 1;   // 0 = Original, 1 = Crimson Megamix
    int cheats_on = 0;      // 0 = Off, 1 = On
    const int num_items = 3;

    float c1 = 60.0f;
    float c2 = 280.0f;
    float c3 = 480.0f;

    while (1) {
        WPAD_ScanPads();
        u32 down = WPAD_ButtonsDown(0);

        if (down & WPAD_BUTTON_HOME) break;
        if (down & WPAD_BUTTON_UP)   cursor = (cursor - 1 + num_items) % num_items;
        if (down & WPAD_BUTTON_DOWN) cursor = (cursor + 1) % num_items;

        if (down & (WPAD_BUTTON_A | WPAD_BUTTON_RIGHT | WPAD_BUTTON_LEFT)) {
            if (cursor == 0) {
                title_choice = !title_choice;
            } else if (cursor == 1) {
                cheats_on = !cheats_on;
            } else if (cursor == 2 && (down & WPAD_BUTTON_A)) {
                write_clean_xml(title_choice);
                break;
            }
        }

        // Smooth daytime sky gradient (top deep blue -> bottom light horizon)
        for (int y = 0; y < 480; y += 8) {
            int t = y;
            int r = 45  + (135 * t) / 480;
            int g = 135 + (85  * t) / 480;
            int b = 225 + (30  * t) / 480;
            u32 sky = ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | 0xFF;
            GRRLIB_Rectangle(0, y, 640, 8, sky, true);
        }

        // Slowly drifting clouds
        c1 += 0.35f; if (c1 > 680) c1 = -110;
        c2 += 0.22f; if (c2 > 680) c2 = -110;
        c3 += 0.45f; if (c3 > 680) c3 = -110;
        draw_cloud(c1, 60);
        draw_cloud(c2, 115);
        draw_cloud(c3, 45);

        // Menu buttons
        for (int i = 0; i < num_items; i++) {
            u32 color = (i == cursor) ? 0xE63946FF : 0x1D3557DD;
            GRRLIB_Rectangle(120, 180 + (i * 70), 400, 48, color, true);
            draw_text(136, 197 + (i * 70), i==0?(title_choice?"TITLE: MEGAMIX":"TITLE: ORIGINAL"):i==1?(cheats_on?"CHEATS: ON":"CHEATS: OFF"):(has_riivo()?"LAUNCH RIIVOLUTION":"SAVE & EXIT TO HBC"), 2.0f, 0xFFFFFFFF);
            if (i == cursor) {
                GRRLIB_Rectangle(116, 176 + (i * 70), 408, 56, 0xFFFFFFFF, false);
            }
        }

        GRRLIB_Render();
    }

    GRRLIB_Exit();
    exit(0);
    return 0;
}
