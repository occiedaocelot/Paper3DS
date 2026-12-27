// Paper 3DS - platform independent game core
#ifndef GAME_H
#define GAME_H
#include <stdint.h>

// same bit values as libctru KEY_*
enum {
    K_A = 1 << 0, K_B = 1 << 1, K_SELECT = 1 << 2, K_START = 1 << 3,
    K_DRIGHT = 1 << 4, K_DLEFT = 1 << 5, K_DUP = 1 << 6, K_DDOWN = 1 << 7,
    K_R = 1 << 8, K_L = 1 << 9, K_X = 1 << 10, K_Y = 1 << 11
};

typedef struct {
    uint32_t held, down;
    int cx, cy;          // circle pad (-156..156), +y = up
    int touching, tx, ty;
} GInput;

void game_init(const void *save, int savelen, unsigned seed);
void game_set_world(const void *data, unsigned size);   // data/world.bin, before game_init
void game_set_ads(const void *data, unsigned size);     // data/ads.bin
void game_set_music(const void *data, unsigned size);   // data/music.bin
void game_set_title(const void *pic);              // 400x240 RGB565 + 8-bit alpha, already rotated
int  game_update(const GInput *in, float dt_ms);   // returns 1 to quit
void game_draw_top(uint16_t *fb);                  // 400x240 RGB565, 3DS rotated layout
void game_draw_bottom(uint16_t *fb);               // 320x240 RGB565, 3DS rotated layout
int  game_save_blob(const void **data, int *len);  // 1 if changed since last call
void game_pause(void);                             // HOME Menu / lid closed
void game_closing(void);                           // saves the run if you close the game mid-match
void game_audio(int16_t *out, int frames);         // 22050 Hz stereo

// provided by the platform (main.c / sim)
int  plat_keyboard(char *buf, int max, const char *hint);   // 1 if confirmed
int  plat_installed(uint64_t title);                         // is this game on the SD card?
void plat_download(const char *url, uint64_t title);         // starts in the background, progress is in dl.h
void plat_cancel(void);
void plat_launch(uint64_t title);                            // starts it once this game has closed
#endif
