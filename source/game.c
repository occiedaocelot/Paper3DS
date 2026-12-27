// Paper 3DS - drawing, menus, sound
#include <stdio.h>
#include "game.h"
#include "font.h"
#include "world.h"
#include "ads.h"
#include "dl.h"

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define HEX(h) RGB(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255)
static uint16_t mix(uint16_t a, uint16_t b, int t) {      // t 0..32
    uint32_t x = (a | ((uint32_t)a << 16)) & 0x07E0F81F, y = (b | ((uint32_t)b << 16)) & 0x07E0F81F;
    x = ((x * (32 - t) + y * t) >> 5) & 0x07E0F81F; return (uint16_t)(x | (x >> 16));
}
static const uint32_t CHEX[MAXP] = {0xFFBF1A, 0xF0413C, 0x36A2F5, 0x35B85A, 0xC95BE0, 0xFF8A2B, 0x2EC9D0, 0xF04E98, 0x9ED62B, 0x2B5FB8, 0xE9B565, 0x0A8F62};
static uint16_t TCOL[8], LAND[MAXP], SIDE[MAXP], TRAIL[MAXP], LIGHT[MAXP], INK[MAXP];
#define GROUND HEX(0xDFF9F0)
#define VOIDC HEX(0xA9D6D2)
#define WHITE 0xFFFF
#define DARK HEX(0x33494D)
#define GREY HEX(0x8FA5A6)

// ---------- canvas ----------
typedef struct { uint16_t *p; int w; } Cv;
static inline void px(Cv *c, int x, int y, uint16_t col, int t) {
    if ((unsigned)x >= (unsigned)c->w || (unsigned)y >= 240) return;
    uint16_t *q = &c->p[x * 240 + 239 - y]; *q = t >= 32 ? col : mix(*q, col, t);
}
static void rect(Cv *c, int x, int y, int w, int h, uint16_t col, int t) {
    int x1 = imin(c->w, x + w), y1 = imin(240, y + h); x = imax(0, x); y = imax(0, y);
    for (; x < x1; x++) { uint16_t *q = &c->p[x * 240 + 240 - y1]; for (int k = y; k < y1; k++, q++) *q = t >= 32 ? col : mix(*q, col, t); }
}
static void pill(Cv *c, int x, int y, int w, int h, int r, uint16_t col, int t) {
    if (r * 2 > h) r = h / 2; if (r * 2 > w) r = w / 2;
    rect(c, x + r, y, w - 2 * r, h, col, t); rect(c, x, y + r, r, h - 2 * r, col, t); rect(c, x + w - r, y + r, r, h - 2 * r, col, t);
    for (int i = 0; i < r; i++) for (int j = 0; j < r; j++) {
        float u = r - i - 0.5f, v = r - j - 0.5f, a = r + 0.5f - sqrtf(u * u + v * v); if (a <= 0) continue; if (a > 1) a = 1; int k = (int)(a * t);
        px(c, x + i, y + j, col, k); px(c, x + w - 1 - i, y + j, col, k); px(c, x + i, y + h - 1 - j, col, k); px(c, x + w - 1 - i, y + h - 1 - j, col, k);
    }
}
static int textw(const Font *f, const char *s) { int w = 0; for (; *s; s++) if (*s >= 32 && *s < 127) w += f->w[*s - 32]; return w; }
static void text(Cv *c, const Font *f, int x, int y, const char *s, uint16_t col, int t) {
    for (; *s; s++) {
        int g = *s - 32; if (g < 0 || g > 94) continue; int w = f->w[g]; const unsigned char *q = f->px + f->off[g];
        for (int j = 0; j < f->h; j++) for (int i = 0; i < w; i++, q++) if (*q > 7) px(c, x + i, y + j, col, ((*q + 1) * t) >> 8);
        x += w;
    }
}
static void ctext(Cv *c, const Font *f, int x, int y, const char *s, uint16_t col, int t) { text(c, f, x - textw(f, s) / 2, y, s, col, t); }
static int frame;
// ---------- UI kit: every screen uses these, so sizes, padding and numbers always match ----------
// One font (Quicksand Bold) in three sizes: big = title and score, med = buttons and values, small = labels and rows
#define SAFE 6                 // nothing important closer than this to a screen edge
#define PAD 8                  // space between text and the end of its pill
#define INKD HEX(0x0C2461)      // navy: all text on white
#define TRAY HEX(0xD9E7FC)      // pale blue boxes inside cards
#define EDGE HEX(0xBDD2F4)      // lower edge of white cards
#define GOLD HEX(0xFFC21A)
#define CARD HEX(0xF6FAFF)
#define LABEL HEX(0x44629F)    // label grey, dark enough to read on white
#define GO HEX(0x139A3C)
#define STOP HEX(0xDB3340)
#define INFO HEX(0x7A3FD0)
#define OFFC HEX(0xD0DDF2)
#define BTN_H 46               // every button, every screen
#define TOG_W 100              // every Music / Sound switch
#define TOG_H 30
static int ui_overflow;        // counts text that did not fit (the PC test fails if this is not 0)
static int lum(uint16_t c) { return ((c >> 11) * 8 * 30 + ((c >> 5) & 63) * 4 * 59 + (c & 31) * 8 * 11) / 100; }
static uint16_t on(uint16_t bg) { return lum(bg) > 112 ? INKD : WHITE; }      // readable text color for any background
static void halo(Cv *c, const Font *f, int x, int y, const char *s, uint16_t col, int t) {     // text over the arena: white edge, dark ink
    x -= textw(f, s) / 2; for (int k = 0; k < 8; k++) text(c, f, x + "\0\1\2\0\2\0\1\2"[k] - 1, y + "\0\0\0\1\1\2\2\2"[k] - 1, s, WHITE, t * 3 / 4); text(c, f, x, y, s, col, t);
}
static void fit(const Font *f, char *s, int w) {
    int n = (int)strlen(s); if (textw(f, s) <= w) return;
    while (n > 1) { s[--n] = 0; char t[64]; snprintf(t, sizeof t, "%s..", s); if (textw(f, t) <= w) { strcpy(s, t); return; } }
}
static void label(Cv *c, int x, int y, int w, int h, const char *s, uint16_t col) {   // centered, always inside its padding
    const Font *f = textw(&F_med, s) <= w - 2 * PAD && h >= 26 ? &F_med : &F_small; if (textw(f, s) > w - 2 * PAD) ui_overflow++;
    ctext(c, f, x + w / 2, y + (h - f->h) / 2, s, col, 32);
}
static void card(Cv *c, int x, int y, int w, int h) { pill(c, x, y + 4, w, h, 13, INKD, 9); pill(c, x, y + 3, w, h, 13, EDGE, 32); pill(c, x, y, w, h, 13, CARD, 32); }
// blue backdrop with faint paper cubes, drawn once and then copied
static uint16_t back[2][400 * 240]; static int backok;
static void make_back(void) {
    for (int k = 0; k < 2; k++) for (int x = 0; x < (k ? 320 : 400); x++) for (int y = 0; y < 240; y++) {
        uint16_t q = mix(HEX(0x18A8FF), HEX(0x0F74E8), y * 32 / 239);
        int mx = k ? 395 + x : 40 + x, my = k ? 60 + y : 10 + y, land = 0;          // lighter continents behind everything
        for (int e = 0; e < 4; e++) land += WM(mx + (e & 1), my + (e >> 1)) != 0; q = mix(q, WHITE, land);
        back[k][x * 240 + 239 - y] = q;
    }
    backok = 1;
}
static void backdrop(Cv *c) { if (!backok) make_back(); memcpy(c->p, back[c->w == 320], (size_t)c->w * 480); }
static void poly(Cv *c, const float *p, int n, uint16_t col, int t) {      // smooth-edged filled shape, p = x, y, x, y...
    float a = 1e9f, b = -1e9f, l = 1e9f, r = -1e9f; for (int i = 0; i < n; i++) { l = fminf(l, p[i * 2]); r = fmaxf(r, p[i * 2]); a = fminf(a, p[i * 2 + 1]); b = fmaxf(b, p[i * 2 + 1]); }
    for (int x = (int)floorf(l); x <= (int)r; x++) for (int y = (int)floorf(a); y <= (int)b; y++) {
        int k = 0; for (int q = 0; q < 4; q++) {
            float u = x + 0.25f + 0.5f * (q & 1), v = y + 0.25f + 0.5f * (q >> 1); int in = 0;
            for (int i = 0, j = n - 1; i < n; j = i++) { float yi = p[i * 2 + 1], yj = p[j * 2 + 1]; if ((yi > v) != (yj > v) && u < (p[j * 2] - p[i * 2]) * (v - yi) / (yj - yi) + p[i * 2]) in ^= 1; }
            k += in;
        }
        if (k) px(c, x, y, col, t * k / 4);
    }
}
static void hexa(Cv *c, float x, float y, float r, uint16_t col, int t) { float p[12]; for (int i = 0; i < 6; i++) { p[i * 2] = x + r * sinf(i * PI2 / 6); p[i * 2 + 1] = y - r * cosf(i * PI2 / 6); } poly(c, p, 6, col, t); }
static void hexbadge(Cv *c, float x, float y, float r, uint16_t col) {       // icon background: light top half, dark lower edge
    hexa(c, x, y + 1.5f, r + 2, INKD, 10); hexa(c, x, y, r + 1.5f, WHITE, 32); hexa(c, x, y, r, mix(col, INKD, 7), 32);
    float w = r * 0.866f, p[8] = {x, y - r, x + w, y - r / 2, x, y, x - w, y - r / 2}; poly(c, p, 4, mix(col, WHITE, 11), 32); float q[8] = {x - w, y - r / 2, x, y, x, y + r, x - w, y + r / 2}; poly(c, q, 4, col, 32);
}
enum { IC_SHIRT, IC_HOME, IC_GLOBE, IC_GEAR, IC_PAD };
static void icon(Cv *c, int k, float x, float y, float s) {      // white picture about 2 * s wide
    if (k == IC_SHIRT) { float p[] = {-.45f,-.8f, .45f,-.8f, 1,-.4f, .75f,.05f, .5f,-.1f, .5f,.85f, -.5f,.85f, -.5f,-.1f, -.75f,.05f, -1,-.4f}; for (int i = 0; i < 20; i += 2) { p[i] = x + p[i] * s; p[i + 1] = y + p[i + 1] * s; } poly(c, p, 10, WHITE, 32); pill(c, (int)(x - s * .22f), (int)(y - s * .95f), (int)(s * .5f), (int)(s * .35f), 2, EDGE, 32); }
    else if (k == IC_HOME) { float p[] = {0,-.95f, 1,-.05f, .7f,-.05f, .7f,.8f, -.7f,.8f, -.7f,-.05f, -1,-.05f}; for (int i = 0; i < 14; i += 2) { p[i] = x + p[i] * s; p[i + 1] = y + p[i + 1] * s; } poly(c, p, 7, WHITE, 32); rect(c, (int)(x - s * .2f), (int)(y + s * .25f), (int)(s * .42f) + 1, (int)(s * .6f), HEX(0xE59A00), 32); }
    else if (k == IC_PAD) {      // game controller
        int w = (int)(s * 2.1f), h = (int)(s * 1.3f), X = (int)x - w / 2, Y = (int)y - h / 2; pill(c, X, Y, w, h, h / 2, WHITE, 32); rect(c, X + w / 5, Y + h / 2 - 1, (int)(s * .6f), 2, HEX(0x7A3FD0), 32); rect(c, X + w / 5 + (int)(s * .3f) - 1, Y + h / 2 - (int)(s * .3f), 2, (int)(s * .6f), HEX(0x7A3FD0), 32);
        pill(c, X + w * 3 / 5, Y + h / 2, 3, 3, 1, STOP, 32); pill(c, X + w * 3 / 5 + 4, Y + h / 2 - 3, 3, 3, 1, GO, 32);
    } else if (k == IC_GLOBE) {
        int r = (int)s; for (int i = -r; i <= r; i++) for (int j = -r; j <= r; j++) { float d = r + 0.5f - dist((float)i, (float)j); if (d <= 0) continue; int land = WM((475 + frame / 2 + i * 20 + MW) % MW, 210 + j * 23) != 0; px(c, (int)x + i, (int)y + j, land ? HEX(0x47D15A) : HEX(0x2F9BFF), d > 1 ? 32 : (int)(d * 32)); }
    } else { for (int i = 0; i < 4; i++) { float a = i * PI2 / 8 + 0.2f, u = cosf(a), v = sinf(a), w = s * .22f, p[8] = {x + u * s + v * w, y + v * s - u * w, x + u * s - v * w, y + v * s + u * w, x - u * s - v * w, y - v * s + u * w, x - u * s + v * w, y - v * s - u * w}; poly(c, p, 4, WHITE, 32); }
        int r = (int)(s * .72f), q = (int)(s * .3f); pill(c, (int)x - r, (int)y - r, r * 2 + 1, r * 2 + 1, r, WHITE, 32); pill(c, (int)x - q, (int)y - q, q * 2 + 1, q * 2 + 1, q, HEX(0x7C8CB0), 32); }
}
static void arrow(Cv *c, int x, int y, int dir) {        // small white < or > button, 20 px
    pill(c, x, y + 2, 20, 20, 7, INKD, 12); pill(c, x, y, 20, 20, 7, WHITE, 32); pill(c, x + 2, y + 2, 16, 16, 5, HEX(0x1668DC), 32); float m = x + 10, p[6] = {m + 4 * dir, y + 10, m - 3 * dir, y + 5, m - 3 * dir, y + 15}; poly(c, p, 3, WHITE, 32);
}
// folded paper ribbon with a title on it
static void banner(Cv *c, int cx, int y, int w, int h, const char *s, uint16_t col, uint16_t ink) {
    int x = cx - w / 2; uint16_t fold = mix(col, INKD, 9), deep = mix(col, INKD, 18);
    for (int e = 0; e < 2; e++) for (int i = 0; i < 20; i++) { int X = e ? x + w - 9 - i : x + 8 + i; int hh = 8 - (i < 4 ? 4 - i : 0) ; rect(c, X, y + h - 1, 1, hh, i > 14 ? deep : fold, 32); }
    for (int j = 0; j < h; j++) { int in = j * 6 / h; rect(c, x + in, y + j, w - in * 2, 1, j > h - 4 ? mix(col, INKD, 4) : col, 32); }
    const Font *f = textw(&F_med, s) <= w - 32 ? &F_med : &F_small; if (textw(f, s) > w - 28) ui_overflow++;
    ctext(c, f, cx, y + (h - 2 - f->h) / 2, s, ink, 32);
}
static void badge(Cv *c, int x, int y, char key, uint16_t bg, uint16_t fg) {          // round (A) / (B) prompt, 20 px
    char k[2] = {key, 0}; pill(c, x, y, 20, 20, 10, bg, 32); ctext(c, &F_small, x + 10, y + 3, k, fg, 32);
}
static void fmt_pct(char *b, int cells) { snprintf(b, 16, "%.2f%%", cells * 100.0 / (total ? total : 1)); }
static void fmt_time(char *b, int ticks) { snprintf(b, 16, "%d:%02d", ticks / 3600, ticks / 60 % 60); }

// ---------- state ----------
enum { TITLE, PLAY, PAUSE, DEAD, WORLD };
static int state, stt, quit, dirty_save, won;
static float acc, camx = MID * 2, camy = MID * 2;
static struct { uint32_t magic; char name[14]; uint8_t color, level, music, sfx; uint32_t best[3], kills, games; uint8_t skin, sel, conq[32]; } sv;
#define OLDSAVE 44             // size of the save before World mode: still loads
static int deadcells, deadkills, deadticks, newbest, watch; static char deadmsg[48];
static uint32_t seed0; static int touch0x, touch0y, touching, tapx, tapy, tapped;
typedef struct { char s[32]; int t; } Pop; static Pop pops[8];
typedef struct { float x, y, vx, vy; int t; uint16_t c; } Bit; static Bit bits[96]; static int nbit;
static char feed[48]; static int feedt; static uint16_t feedc;
static const void *title_pic;
void game_set_title(const void *p) { title_pic = p; }
static uint16_t title_buf[400 * 240]; static int title_ok;
static void make_title(void) {      // cut-out letters over the blue backdrop with a soft shadow, built once
    const uint16_t *q = (const uint16_t *)title_pic; const uint8_t *al = (const uint8_t *)title_pic + 400 * 240 * 2; if (!backok) make_back();
    for (int i = 0; i < 400 * 240; i++) {
        int y = 239 - i % 240, x = i / 240, sh = x > 3 && y > 4 ? al[i - 3 * 240 + 5] : 0; uint16_t g = mix(back[0][i], INKD, sh * 9 / 255);
        title_buf[i] = mix(g, q[i], (al[i] * 32 + 127) / 255);
    }
    title_ok = 1;
}
static int landflash[MAXP], mapfull;
static const char *NAMES[] = {"Doodle", "Origami", "Snips", "Biscuit", "Captain Glue", "Scribbles", "Pickle", "Tape Ace", "Turbo", "Waffles", "Mr. Folds", "Crayon", "Noodle", "Rocket", "Zigzag", "Marbles", "Sir Cuts", "Pixel", "Stapler", "Bubbles", "Comet", "Tofu", "Blobby", "Papercut", "Goose", "Nacho", "Inky", "Yeti"};
#define NNAMES ((int)(sizeof NAMES / sizeof *NAMES))

// ---------- sound: everything is made with math, no sound files ----------
typedef struct { float ph, f, slide, v, dec; int type; } Voice; static Voice vo[12];
static int vnext = 6;
static void tone(int slot, float f, float slide, float v, float dec, int type) { Voice n = {0, f, slide, v, dec, type}; vo[slot] = n; }
static void sfx(float f, float slide, float v, float dec, int type) { if (!sv.sfx) return; tone(vnext, f, slide, v, dec, type); if (++vnext > 11) vnext = 6; }
static int mstep, mleft; static uint32_t nz = 1;
static float note(int n) { return 440.0f * powf(2, (n - 69) / 12.0f); }
static void music_step(void) {
    static const int ch[8][4] = {{60, 64, 67, 71}, {57, 60, 64, 67}, {53, 57, 60, 64}, {55, 59, 62, 65}, {60, 64, 67, 71}, {52, 55, 59, 62}, {53, 57, 60, 64}, {55, 59, 62, 67}};
    static const int pat[16] = {0, -1, 2, -1, 1, -1, 3, 2, -1, 1, 2, -1, 3, -1, 2, 1};
    static const int mel[32] = {76, 0, 0, 79, 0, 0, 74, 0, 72, 0, 0, 0, 71, 0, 72, 0, 69, 0, 0, 72, 0, 0, 74, 0, 71, 0, 67, 0, 0, 0, 0, 0};
    int bar = (mstep / 16) & 7, s = mstep & 15; const int *c = ch[bar];
    if (pat[s] >= 0) tone(mstep & 1, note(c[pat[s]] + 12), 0, 0.10f, 0.99975f, 1);
    if (s == 0 || s == 10) tone(2, note(c[0] - 24), 0, 0.22f, 0.99985f, 0);
    if (mstep & 128) { int m = mel[(mstep / 2) & 31]; if (m && !(mstep & 1)) tone(3, note(m), 0, 0.11f, 0.9998f, 1); }
    if ((s & 7) == 4) tone(4, 0, 0, 0.03f, 0.9985f, 2);
    mstep = (mstep + 1) & 255;
}
// a real song (4-bit IMA ADPCM, stereo 22050 Hz, loops forever). Without one, the tune above plays instead
static const uint8_t *song; static uint32_t songlen, songpos; static int spv[2], six[2]; static float songvol;
void game_set_world(const void *data, unsigned size) { world_data((const uint8_t *)data, size); }
void game_set_music(const void *data, unsigned size) {
    const uint8_t *d = (const uint8_t *)data; if (!d || size < 9 || memcmp(d, "IMA2", 4)) return;
    songlen = d[4] | (uint32_t)d[5] << 8 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 24; if (songlen > size - 8) songlen = size - 8; song = d + 8;
}
static int ima(int code, int k) {
    static const int16_t st[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
    static const int8_t it[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    int s = st[six[k]], q = s >> 3; if (code & 4) q += s; if (code & 2) q += s >> 1; if (code & 1) q += s >> 2;
    spv[k] = imax(-32768, imin(32767, spv[k] + (code & 8 ? -q : q))); six[k] = imax(0, imin(88, six[k] + it[code & 7])); return spv[k];
}
void game_audio(int16_t *out, int frames) {
    float want = !sv.music ? 0 : state == PAUSE ? 0.4f : 1;       // quieter while paused, smooth on and off
    for (int i = 0; i < frames; i++) {
        float ml = 0, mr = 0;
        if (song) {
            songvol += (want - songvol) * 0.0008f;
            if (want > 0 || songvol > 0.002f) {
                if (songpos >= songlen) { songpos = 0; spv[0] = spv[1] = six[0] = six[1] = 0; }
                int b = song[songpos++]; ml = ima(b & 15, 0) * songvol; mr = ima(b >> 4, 1) * songvol;
            }
        } else if (sv.music) { if (--mleft <= 0) { mleft = 2950; music_step(); } }
        float m = 0;
        for (int k = 0; k < 12; k++) {
            Voice *v = &vo[k]; if (v->v < 0.0008f) continue; float w;
            v->ph += v->f / 22050.0f; if (v->ph >= 1) v->ph -= 1; v->f += v->slide; if (v->f < 20) v->f = 20;
            if (v->type == 2) { nz = nz * 1103515245u + 12345u; w = ((nz >> 16) & 255) / 127.5f - 1; }
            else { float t = v->ph < 0.5f ? v->ph * 4 - 1 : 3 - v->ph * 4; w = v->type ? t : t * (1.5f - 0.5f * t * t); }
            m += w * v->v; v->v *= v->dec;
        }
        m = m * 1.2f / (1 + fabsf(m) * 0.7f); if (m > 1) m = 1; if (m < -1) m = -1;
        float l = m * 15000 + ml, r = m * 15000 + mr; out[i * 2] = (int16_t)(l > 32000 ? 32000 : l < -32000 ? -32000 : l); out[i * 2 + 1] = (int16_t)(r > 32000 ? 32000 : r < -32000 ? -32000 : r);
    }
}
static void click(void) { sfx(700, 0.05f, 0.25f, 0.9985f, 1); }

// ---------- helpers ----------
static void colors_init(void) {
    for (int i = 0; i < MAXP; i++) {
        uint16_t c = HEX(CHEX[i]); LAND[i] = c; SIDE[i] = mix(c, HEX(0x1A2A30), 10); TRAIL[i] = mix(c, WHITE, 4); LIGHT[i] = mix(c, WHITE, 15); INK[i] = mix(c, HEX(0x1A2A30), 12);
    }
}
// land patterns: small tiles that repeat over your land. 0 = plain land color, 1 = darker, the rest are fixed colors
enum { NSKIN = 6 };
static const char *SKIN[NSKIN] = {"Plain", "Seeds", "Stars", "Candy", "Stripes", "Checks"};
static uint8_t tile[NSKIN][32][32]; static int pskin[MAXP], country = -1, target = -1, conquered;
static void skins_init(void) {
    TCOL[2] = WHITE; TCOL[3] = HEX(0xFFE14A); TCOL[4] = HEX(0x2FC4F5); TCOL[5] = HEX(0xF0304F); TCOL[6] = HEX(0x3CCB3C); memset(tile, 0, sizeof tile);
    for (int x = 0; x < 32; x++) for (int y = 0; y < 32; y++) {
        for (int k = 0; k < 2; k++) {
            float u = (float)(((x + (k ? 24 : 8)) & 31) - 16), v = (float)(((y + (k ? 24 : 8)) & 31) - 16);
            if (u * u / 3.5f + (v + 1) * (v + 1) / 9.0f < (v < 0 ? 0.8f : 1.1f)) tile[1][x][y] = 1;                                       // seeds
            float r = dist(u, v), a = atan2f(u, -v), w = fabsf(fmodf(a + PI2 * 2, PI2 / 5) - PI2 / 10) / (PI2 / 10);                     // five-point stars
            if (r < 2.9f + 4.0f * w * w) tile[2][x][y] = 2;
        }
        static const int SP[6][4] = {{5, 5, 1, 0}, {20, 8, 0, 1}, {12, 17, 1, 1}, {27, 20, 1, 0}, {5, 27, 0, 1}, {20, 28, 1, -1}};
        for (int k = 0; k < 6; k++) for (int q = -2; q <= 2; q++) if (abs(x - SP[k][0] - q * SP[k][2]) + abs(y - SP[k][1] - q * SP[k][3]) <= 1) tile[3][x][y] = (uint8_t)(2 + k % 5);
        if (((x + y) & 15) < 6) tile[4][x][y] = 1;
        if (((x >> 3) ^ (y >> 3)) & 1) tile[5][x][y] = 1;
    }
}
static int has(int c) { return sv.conq[c >> 3] >> (c & 7) & 1; }
static int nconq(void) { int n = 0; for (int i = 0; i < nctry; i++) n += has(i); return n; }
static void start_world(int demo) {
    autopilot = demo; level = demo ? 2 : sv.level; rs ^= seed0 + (uint32_t)stt * 7919u + (uint32_t)frame * 104729u; if (!rs) rs = 1;
    int used[NNAMES] = {0}; int cols[MAXP], n = 0; for (int i = 0; i < MAXP; i++) if (i != sv.color) cols[n++] = i;
    for (int i = n - 1; i > 0; i--) { int j = rnd(i + 1), t = cols[i]; cols[i] = cols[j]; cols[j] = t; }
    for (int i = 0; i < MAXP; i++) {
        P[i].color = i ? cols[i - 1] : sv.color; int k; do k = rnd(NNAMES); while (used[k]); used[k] = 1;
        snprintf(P[i].name, sizeof P[i].name, "%s", !i && !demo ? sv.name : NAMES[k]);
    }
    for (int i = 0; i < MAXP; i++) pskin[i] = i ? (rnd(2) ? 1 + rnd(NSKIN - 1) : 0) : sv.skin;
    nplayers = MAXP; target = demo ? -1 : country; conquered = 0; if (target >= 0) invade(target); else world_reset(-1);
    memset(pops, 0, sizeof pops); memset(bits, 0, sizeof bits); feedt = 0; memset(landflash, 0, sizeof landflash);
    camx = P[0].x * 2; camy = P[0].y * 2; watch = 0; mapfull = 1;
}
static int ranked(int *o) {
    int n = 0; for (int i = 0; i < nplayers; i++) if (P[i].alive) { int j = n++; while (j > 0 && P[o[j - 1]].cells < P[i].cells) { o[j] = o[j - 1]; j--; } o[j] = i; } return n;
}
static void burst(float x, float y, uint16_t c, int n, float sp) {
    for (int i = 0; i < n; i++) { float a = frnd() * PI2, v = sp * (0.3f + frnd()); Bit b = {x * 2, y * 2, cosf(a) * v, sinf(a) * v - 0.8f, 20 + rnd(20), c}; bits[nbit++ % 96] = b; }
}
static void say(const char *s, uint16_t c) { snprintf(feed, sizeof feed, "%s", s); feedt = 130; feedc = c; }
static const char *LV[3] = {"Easy", "Normal", "Hard"};
// best for the chosen level, or the best from another level if this one has none yet. which = level it came from
static int best_saved(int *which) {
    int l = sv.level; if (!sv.best[l]) for (int i = 0; i < 3; i++) if (sv.best[i] > sv.best[l]) l = i;
    if (which) *which = l; return (int)sv.best[l];
}
// every way a run can end goes through here: dying, winning, quitting from Pause, closing the game
static void record(void) {
    if (P[0].peak > deadcells) deadcells = P[0].peak;
    deadkills = P[0].kills; deadticks = P[0].ticks; newbest = !conquest && (uint32_t)deadcells > sv.best[sv.level];
    if (newbest) sv.best[sv.level] = (uint32_t)deadcells;
    sv.kills += (uint32_t)deadkills; sv.games++; dirty_save = 1;
}
static void finish(void) { record(); state = DEAD; stt = 0; }
void game_closing(void) { if (state == PLAY || state == PAUSE) { deadcells = 0; record(); state = TITLE; } }
static void events(void) {
    char b[48];
    for (int e = 0; e < nev; e++) {
        Event *v = &evs[e]; int w = v->who, col = P[w].color;
        if (v->type == EV_CAPTURE) {
            landflash[w] = 14;
            if (w == 0 && state == PLAY) {
                Pop p = {"", 70}; p.s[0] = '+'; fmt_pct(p.s + 1, v->n);
                if (v->n > 40) { memmove(pops + 1, pops, sizeof pops - sizeof *pops); pops[0] = p; float f = 520 + (v->n > 9000 ? 300 : v->n / 30.0f); sfx(f, 0.03f, 0.3f, 0.9994f, 1); sfx(f * 1.5f, 0.03f, 0.2f, 0.9995f, 1); }
            }
        } else {
            burst(v->x, v->y, LAND[col], 26, 2.6f);
            if (w == 0 && state == PLAY) {
                const char *k = v->by >= 0 ? P[v->by].name : "";
                if (v->why == WHY_CUT) snprintf(deadmsg, sizeof deadmsg, "%s cut your trail!", k);
                else if (v->why == WHY_SELF) snprintf(deadmsg, sizeof deadmsg, "You hit your own trail!");
                else if (v->why == WHY_CRASH) snprintf(deadmsg, sizeof deadmsg, "You crashed into %s!", k);
                else snprintf(deadmsg, sizeof deadmsg, "%s took all your land!", k);
                watch = v->by > 0 ? v->by : 0; sfx(400, -0.02f, 0.45f, 0.9997f, 1); sfx(0, 0, 0.25f, 0.9992f, 2); deadcells = 0; finish();
            } else if (v->by == 0 && state == PLAY) {
                snprintf(b, sizeof b, "%s %s!", v->why == WHY_LAND ? "You took over" : v->why == WHY_CRASH ? "You smashed" : "You cut off", P[w].name);
                say(b, INK[col]); sfx(300, 0.05f, 0.35f, 0.9994f, 1); sfx(900, 0.05f, 0.2f, 0.9992f, 1);
            }
        }
    }
}
static void turn_to(float a) { P[0].want = a; }
static int hit(int x, int y, int w, int h) { return tapped && tapx >= x && tapx < x + w && tapy >= y && tapy < y + h; }

void game_init(const void *save, int len, unsigned seed) {
    memset(&sv, 0, sizeof sv);
    if (save && len >= OLDSAVE && len <= (int)sizeof sv) memcpy(&sv, save, (size_t)len);
    if (sv.magic != 0x50335331 || sv.color >= MAXP || sv.level > 2 || sv.skin >= NSKIN) { memset(&sv, 0, sizeof sv); sv.magic = 0x50335331; strcpy(sv.name, "Player"); sv.level = 1; sv.music = sv.sfx = 1; }
    sv.name[13] = 0; seed0 = seed; colors_init(); skins_init(); if (sv.sel >= nctry) sv.sel = 0; state = TITLE; start_world(1);
}
void game_pause(void) { if (state == PLAY) { state = PAUSE; stt = 0; } }
int game_save_blob(const void **d, int *l) { if (!dirty_save) return 0; dirty_save = 0; *d = &sv; *l = sizeof sv; return 1; }

static void play(void) {
    click(); start_world(0); state = PLAY; stt = 0; won = 0;
    if (conquest) { char b[48]; snprintf(b, sizeof b, "Conquer %s!", ctry[target].name); say(b, DARK); } else say("Go claim some land!", DARK);
}
static float wcx, wcy; static int mapdirty = 1, tab = 1;
static const int POS[4] = {0, 2, 4, 1}, TABAT[5] = {0, 3, 1, -1, 2};     // tab <-> place on the bar (-1 = the World map)
static int ad_input(uint32_t d);
static void to_map(void) { click(); state = WORLD; stt = 0; mapdirty = 1; wcx = ctry[sv.sel].x; wcy = ctry[sv.sel].y; }
static void pick(int c) { if (c == sv.sel || c < 0 || c >= nctry) return; sv.sel = (uint8_t)c; dirty_save = 1; click(); }
static void step_map(int dx, int dy) {       // nearest country in that direction (east and west wrap around)
    int best = -1, bc = 1 << 30; for (int i = 0; i < nctry; i++) if (i != sv.sel) {
        int u = ctry[i].x - ctry[sv.sel].x, v = ctry[i].y - ctry[sv.sel].y; if (u > MW / 2) u -= MW; if (u < -MW / 2) u += MW;
        int al = u * dx + v * dy, cr = abs(u * dy) + abs(v * dx), cost = al + cr * 5 / 2; if (al > 0 && cost < bc) { bc = cost; best = i; }
    } pick(best);
}
static void to_title(void) { country = -1; click(); state = TITLE; stt = 0; start_world(1); }

static void tick(void) {
    if (state == PAUSE || state == TITLE || state == WORLD) return;
    if (conquered) nev = 0; else { world_tick(); events(); }
    int f = 0; if (!P[0].alive) { if (!P[watch].alive) { int o[MAXP]; if (ranked(o)) watch = o[0]; } f = watch; } else watch = 0;
    float tx = P[f].x * 2, ty = P[f].y * 2;
    if (state == DEAD && stt < 50) { tx = camx; ty = camy; }          // look at where it happened first
    float k = state == PLAY ? 0.22f : 0.06f; camx += (tx - camx) * k; camy += (ty - camy) * k;
    for (int i = 0; i < nplayers; i++) {
        Player *p = &P[i]; if (landflash[i]) landflash[i]--;
        int o = p->alive ? at(own, p->x, p->y) : 0;
        if (o && o <= MAXP && o != i + 1 && !(p->ticks & 3)) burst(p->x - cosf(p->a) * 3, p->y - sinf(p->a) * 3, SIDE[P[o - 1].color], 1, 0.9f);
    }
    for (int i = 0; i < 96; i++) if (bits[i].t) { Bit *b = &bits[i]; b->t--; b->x += b->vx; b->y += b->vy; b->vy += 0.09f; }
    for (int i = 0; i < 8; i++) if (pops[i].t) pops[i].t--;
    if (feedt) feedt--;
    if (state == PLAY && conquest && P[0].alive) {
        int left = 0; for (int i = 1; i < nplayers; i++) left += P[i].alive;
        if (!left || P[0].cells >= goal_cells(target)) {
            sv.conq[target >> 3] |= (uint8_t)(1 << (target & 7)); conquered = 1;
            for (int i = 1; i < nplayers; i++) if (P[i].alive) { burst(P[i].x, P[i].y, LAND[P[i].color], 14, 2.6f); P[i].alive = 0; } for (int i = 0; i < nplayers; i++) clear_trail(i);
            for (int k = 0; k < S * S; k++) if (own[k] != OUT) own[k] = 1;      // your color floods the whole country
            P[0].cells = P[0].peak = deadcells = total; landflash[0] = 30; for (int i = 0; i < 12; i++) burst(P[0].x + rnd(120) - 60, P[0].y + rnd(80) - 40, TCOL[2 + rnd(5)], 7, 2.2f); snprintf(deadmsg, sizeof deadmsg, nconq() == nctry ? "WORLD CONQUERED!" : "Country conquered!");
            sfx(523, 0, 0.3f, 0.9997f, 1); sfx(659, 0, 0.3f, 0.9997f, 1); sfx(784, 0, 0.3f, 0.9998f, 1); finish();
        }
    }
    if (state == PLAY && !conquest && !won && P[0].cells > total * 0.97f) { won = 1; deadcells = P[0].cells; snprintf(deadmsg, sizeof deadmsg, "YOU OWN THE WHOLE MAP!"); finish(); }
}
static const uint8_t *adart; static int adsel, adask, adrun = -1, adown[NADS];    // adown = already installed
static void ads_check(void) { for (int i = 0; i < NADS; i++) adown[i] = plat_installed(ADS[i].title); }
static int ad_busy(void) { return dl_state >= DL_CONNECT && dl_state <= DL_FINISH; }
static int ad_now(void) { int n = 0, o[NADS]; for (int i = 0; i < NADS; i++) if (!adown[i]) o[n++] = i; return n ? o[(frame / 420) % n] : (frame / 420) % NADS; }     // the Home ad prefers games you don't have
#define AIC 36
#define ADX(i) (160 - NADS * 27 + (i) * 54 + 9)      // icons centered in the Games tab
#define BX 212
// Games tab buttons. Nothing downloads until you say yes
static int ad_input(uint32_t d) {
    static int was; int fin = was && !ad_busy(); was = ad_busy(); if (fin) { ads_check(); if (dl_state == DL_DONE) { sfx(784, 0, 0.3f, 0.9997f, 1); sfx(1046, 0, 0.3f, 0.9998f, 1); } }
    if (ad_busy()) { if ((d & K_B) || hit(80, 124, 160, 42)) { plat_cancel(); click(); } return 1; }
    int mv = 0; if (d & (K_L | K_DUP)) mv = -1; if (d & (K_R | K_DDOWN)) mv = 1; int to = mv ? (adsel + mv + NADS) % NADS : -1; for (int i = 0; i < NADS; i++) if (hit(ADX(i) - 8, 8, AIC + 16, 50)) to = i;
    if (to >= 0) { if (to != adsel) { adsel = to; adask = 0; adrun = -1; click(); } return 1; }
    int have = adown[adsel], yes = 0, ran = adrun == adsel && dl_state >= DL_DONE;
    if (ran) { if (!((d & K_A) || hit(60, 124, 200, 42))) { if (!(d & K_B)) return 0; adrun = -1; return 1; } if (dl_state == DL_DONE) { click(); plat_launch(ADS[adsel].title); quit = 1; return 1; } yes = 1; }
    else if (adask) { if ((d & K_A) || hit(18, 124, 138, 42)) yes = 1; else if ((d & K_B) || hit(164, 124, 138, 42)) { adask = 0; click(); return 1; } else return 0; }
    else if (have) { if ((d & K_A) || hit(18, 116, 138, 46)) { click(); plat_launch(ADS[adsel].title); quit = 1; return 1; } if ((d & K_Y) || hit(164, 116, 138, 46)) { adask = 1; click(); return 1; } return 0; }
    else { if ((d & K_A) || hit(60, 116, 200, 46)) { adask = 1; click(); return 1; } return 0; }
    if (yes) { adask = 0; adrun = adsel; click(); plat_download(ADS[adsel].url, ADS[adsel].title); return 1; } return 0;
}
int game_update(const GInput *in, float dt) {
    uint32_t d = in->down; frame++; stt++; tapped = 0;
    if (in->touching && !touching) { tapped = 1; tapx = touch0x = in->tx; tapy = touch0y = in->ty; }
    int drag = in->touching && touching; touching = in->touching;
    if (state == TITLE) {
        int home = tab == 1, go = -1;                                   // bar: Skins, Games, Home, World, Setup
        if (ad_busy()) { ad_input(d); go = -2; } else if (tab == 3 && ad_input(d)) go = -2;
        else if (tapped && tapy >= 184) go = tapx / 64; else if (d & K_DLEFT) go = imax(0, POS[tab] - 1); else if (d & K_DRIGHT) go = imin(4, POS[tab] + 1); else if (d & K_SELECT) go = 3; else if ((d & K_B) && !home) go = 2;
        else if (home && hit(8, 138, 304, 44)) { adsel = ad_now(); go = 1; }
        if (go == -2) {}
        else if (go == 3) { if (nctry) { tab = 1; to_map(); } }
        else if (go >= 0) { if (TABAT[go] != tab) { tab = TABAT[go]; adask = 0; if (tab == 3) ads_check(); click(); } }
        else if (tab == 3) {}
        else if ((d & (K_A | K_START)) || (home && tapped && dist((float)tapx - 160, (float)tapy - 93) < 47)) play();
        else if ((d & K_Y) || (home && hit(50, 4, 220, 38))) { click(); char b[14]; strcpy(b, sv.name); if (plat_keyboard(b, sizeof b, "Your name") && b[0]) { strcpy(sv.name, b); dirty_save = 1; } }
        else if ((d & K_L) || (home && hit(0, 47, 50, 82))) { sv.color = (uint8_t)((sv.color + MAXP - 1) % MAXP); dirty_save = 1; click(); }
        else if ((d & K_R) || (home && hit(50, 47, 54, 82))) { sv.color = (uint8_t)((sv.color + 1) % MAXP); dirty_save = 1; click(); }
        else if (d & (K_DUP | K_DDOWN)) { sv.skin = (uint8_t)((sv.skin + (d & K_DUP ? NSKIN - 1 : 1)) % NSKIN); dirty_save = 1; click(); }
        else if (home && hit(212, 47, 50, 82)) { sv.level = (uint8_t)((sv.level + 2) % 3); dirty_save = 1; click(); }
        else if ((d & K_X) || (home && hit(262, 47, 58, 82))) { sv.level = (uint8_t)((sv.level + 1) % 3); dirty_save = 1; click(); }
        else if (tab == 0) {
            for (int i = 0; i < MAXP; i++) if (hit(28 + (i % 6) * 44, 36 + (i / 6) * 31, 44, 31)) { sv.color = (uint8_t)i; dirty_save = 1; click(); }
            for (int i = 0; i < NSKIN; i++) if (hit(17 + i * 48, 103, 48, 66)) { sv.skin = (uint8_t)i; dirty_save = 1; click(); }
        } else if (tab == 2) { if (hit(42, 42, 236, 38)) { sv.music ^= 1; dirty_save = 1; click(); } else if (hit(42, 80, 236, 38)) { sv.sfx ^= 1; dirty_save = 1; click(); } }
    } else if (state == WORLD) {
        static int rep; int x = !!(in->held & K_DRIGHT) - !!(in->held & K_DLEFT), y = !!(in->held & K_DDOWN) - !!(in->held & K_DUP);
        if (in->cx * in->cx + in->cy * in->cy > 70 * 70) { if (abs(in->cx) > abs(in->cy)) x = in->cx > 0 ? 1 : -1; else y = in->cy > 0 ? -1 : 1; }
        if (x) y = 0; if (!x && !y) rep = 0; else if (rep++ == 0 || (rep > 18 && rep % 7 == 0)) step_map(x, y);
        if (d & K_L) pick((sv.sel + nctry - 1) % nctry); if (d & K_R) pick((sv.sel + 1) % nctry);
        if (tapped && tapy >= 30 && tapy < 176) {        // tap a country, or close to one
            int mx = tapx * 3 + 1, my = (tapy - 30) * 3 + 1, c = my < MH ? WM(mx, my) - 1 : -1, bd = 40 * 40;
            if (c < 0) for (int i = 0; i < nctry; i++) { int u = ctry[i].x - mx, v = ctry[i].y - my; if (u * u + v * v < bd) { bd = u * u + v * v; c = i; } }
            pick(c);
        }
        if ((d & (K_A | K_START)) || hit(112, 186, 200, BTN_H)) { country = sv.sel; play(); }
        else if ((d & K_B) || hit(8, 186, 98, BTN_H)) to_title();
        wcx += (ctry[sv.sel].x - wcx) * 0.18f; wcy += (ctry[sv.sel].y - wcy) * 0.18f;
    } else if (state == PLAY) {
        if ((d & K_START) || hit(BX, 186, 100, BTN_H)) { click(); state = PAUSE; stt = 0; }
        else {
            int x = !!(in->held & K_DRIGHT) - !!(in->held & K_DLEFT), y = !!(in->held & K_DDOWN) - !!(in->held & K_DUP);
            if (in->cx * in->cx + in->cy * in->cy > 40 * 40) turn_to(atan2f((float)-in->cy, (float)in->cx));
            else if (x || y) turn_to(atan2f((float)y, (float)x));
            else if (drag) {
                float u = (float)(in->tx - touch0x), v = (float)(in->ty - touch0y), l = dist(u, v);
                if (l > 7) turn_to(atan2f(v, u));
                if (l > 34) { touch0x = in->tx - (int)(u * 34 / l); touch0y = in->ty - (int)(v * 34 / l); }
            }
        }
    } else if (state == PAUSE) {
        if ((d & (K_A | K_START)) || hit(57, 52, 206, BTN_H)) { click(); state = PLAY; }
        else if ((d & K_SELECT) || hit(57, 105, TOG_W, TOG_H)) { sv.music ^= 1; dirty_save = 1; click(); }
        else if (hit(163, 105, TOG_W, TOG_H)) { sv.sfx ^= 1; dirty_save = 1; click(); }
        else if ((d & K_B) || hit(57, 142, 206, BTN_H)) { deadcells = 0; record(); if (conquest) to_map(); else to_title(); }
    } else if (state == DEAD && stt > 35) {
        if ((d & (K_A | K_START)) || hit(30, 138, 260, BTN_H)) { if (conquered) to_map(); else play(); }
        else if ((d & K_B) || hit(30, 188, 260, BTN_H)) { if (conquest && !conquered) to_map(); else to_title(); }
    }
    // screen runs at 60, the game runs at 60: treat tiny clock wobble as exactly one step
    if (dt > 11 && dt < 22) dt = 1000.0f / 60;
    acc += dt; int n = 0; while (acc > 1000.0f / 60 - 0.01f && n < 5) { acc -= 1000.0f / 60; tick(); n++; } if (n == 5) acc = 0;
    return quit;
}

// ---------- the world, top screen ----------
#define CW 207
#define CH 127
static uint16_t cc[CW][CH];
static void blow_up(Cv *c, int px0, int py0, int cx0, int cy0, int quick) {      // quick = plain soft blend, for the world map with its many thin borders
    // blow it up 2x. Where colors meet, work out a smooth curve through the squares instead of stairs
    static const uint8_t W4[4] = {9, 78, 40, 1};
    for (int x = 0; x < 400; x++) {
        int ax = px0 + x, i = (ax >> 1) - cx0, sx = ax & 1 ? 1 : -1; const uint16_t *a = cc[i], *b = cc[i + sx];
        uint16_t *out = &c->p[x * 240 + 239];
        for (int y = 0; y < 240; y++, out--) {
            int ay = py0 + y, j = (ay >> 1) - cy0, sy = ay & 1 ? 1 : -1; uint16_t m = a[j];
            if (b[j] == m && a[j + sy] == m && b[j + sy] == m) { *out = m; continue; }
            if (quick) {
                #define EX(v) (((v) | ((uint32_t)(v) << 16)) & 0x07E0F81F)
                uint32_t r = ((EX(m) * 9 + EX(b[j]) * 3 + EX(a[j + sy]) * 3 + EX(b[j + sy])) >> 4) & 0x07E0F81F; *out = (uint16_t)(r | (r >> 16)); continue;
            }
            uint16_t col[8]; int wt[8], n = 0, wm = 0;
            for (int u = 0; u < 4; u++) { const uint16_t *q = cc[i + (u - 1) * sx]; for (int v = 0; v < 4; v++) {
                uint16_t e = q[j + (v - 1) * sy]; int w = W4[u] * W4[v], k; if (e == m) { wm += w; continue; }
                for (k = 0; k < n && col[k] != e; k++) {} if (k == n) { if (n == 8) continue; col[n] = e; wt[n++] = 0; } wt[k] += w; } }
            int bk = 0; for (int k = 1; k < n; k++) if (wt[k] > wt[bk]) bk = k;
            int t = (wt[bk] * 32 / (wm + wt[bk]) - 16) * 7 / 4 + 16; *out = t <= 0 ? m : t >= 32 ? col[bk] : mix(m, col[bk], t);
        }
    }
}
static void draw_world(Cv *c) {
    int px0 = (int)floorf(camx) - 200, py0 = (int)floorf(camy) - 120, cx0 = (px0 >> 1) - 2, cy0 = (py0 >> 1) - 2;
    uint16_t land[MAXP], trailc[MAXP], ghost[MAXP], line[MAXP];
    for (int i = 0; i < MAXP; i++) {
        int k = P[i].color; land[i] = landflash[i] ? mix(LAND[k], WHITE, landflash[i]) : LAND[k]; trailc[i] = TRAIL[k];
        ghost[i] = mix(GROUND, LAND[k], imin(30, P[i].ghost * 3 / 4)); line[i] = mix(LAND[k], SIDE[k], 14);
    }
    for (int i = 0; i < CW; i++) {
        int x = cx0 + i, last = 0, ago = 9, shore = 0; uint16_t *q = cc[i];
        for (int j = -4; j < CH; j++) {
            int y = cy0 + j, v = OUT, t = 0;
            if ((unsigned)x < S && (unsigned)y < S) { int k = x * S + y; v = own[k]; t = trl[k]; }
            uint16_t col;
            if (v && v <= MAXP) { col = last && last != v && ago < 2 ? line[last - 1] : land[v - 1]; 
                if (last != v && last && ago < 2) { ago++; if (ago >= 2) { last = v; ago = 0; } } else { last = v; ago = 0; }
                // little tufts of grass
                if (j >= 0 && !(((unsigned)x * 7 + (unsigned)y * 3) & 0)) { unsigned h = ((unsigned)(x >> 5) * 73856093u) ^ ((unsigned)(y >> 5) * 19349663u); int gx = 4 + (int)(h % 23), gy = 4 + (int)((h >> 6) % 22), u = (x & 31) - gx, w = (y & 31) - gy;
                    if ((h & 0x3000) == 0 && ((u == 0 && w >= 0 && w < 3) || (u == 2 && w > 0 && w < 3) || (u == -2 && w == 2))) col = line[v - 1]; }
            } else {
                col = v == OUT ? VOIDC : v ? ghost[v - GHOST] : GROUND;
                if (conquest && v == OUT) { col = shore ? HEX(0x9CC9BC) : HEX(0x35B4EE); if (shore) shore--; }      // sea, and the paper edge of the country
                else if (conquest) shore = 3;
                if (last && ago < 3) { col = SIDE[P[last - 1].color]; ago++; } else last = 0;
            }
            if (v && v <= MAXP && pskin[v - 1] && col == land[v - 1]) { int e = tile[pskin[v - 1]][x & 31][y & 31]; if (e) col = e == 1 ? line[v - 1] : TCOL[e]; }
            if (t) col = mix(col, trailc[t - 1], 18);
            if (j >= 0) q[j] = col;
        }
    }
    blow_up(c, px0, py0, cx0, cy0, 0);
}
static float cubeh = 7;       // cube height: flat in matches, a full cube in the menu
static uint8_t cubeskin;       // pattern on the big menu cube (0 in matches)
static const uint8_t (*cubetile)[32];
static void cube(Cv *c, float sx, float sy, float a, int k, int t, float z) {      // z = size, 1 in the game
    const float H = cubeh * z, R = 7.2f * z; float ca = cosf(a), sa = sinf(a); int x0 = (int)floorf(sx - 11 * z), y0 = (int)floorf(sy - H - 11 * z), nx = (int)(23 * z), ny = (int)(H + 23 * z);
    // each sample looks straight down the cube's height and finds the first face it meets (no stepping, so big cubes stay cheap)
    float ic = 1 / (fabsf(ca) < 0.001f ? 0.001f : ca), is = 1 / (fabsf(sa) < 0.001f ? 0.001f : sa); uint16_t mid = mix(SIDE[k], LAND[k], 12);
    for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) {
        int top = 0, s1 = 0, s2 = 0, sh = 0;
        for (int q = 0; q < 4; q++) {
            float u = x0 + i + 0.25f + 0.5f * (q & 1) - sx, v = y0 + j + 0.25f + 0.5f * (q >> 1) - sy + H, lx = u * ca + v * sa, ly = -u * sa + v * ca;
            float a0 = (lx - R) * is, a1 = (lx + R) * is, b0 = (ly - R) * ic, b1 = (ly + R) * ic, t0;
            if (a0 > a1) { t0 = a0; a0 = a1; a1 = t0; } if (b0 > b1) { t0 = b0; b0 = b1; b1 = t0; }
            float in = a0 > b0 ? a0 : b0, ex = a1 < b1 ? a1 : b1;
            if (ex >= 0 && in <= H && in <= ex) { if (in <= 0) top++; else if (a0 > b0) s1++; else s2++; }
            else { float w = v - H - 3 * z, g = u - 2 * z; if (fabsf(g * ca + w * sa) <= R && fabsf(-g * sa + w * ca) <= R) sh++; }
        }
        int n = top + s1 + s2 + sh; if (!n) continue; int X = x0 + i, Y = y0 + j;
        if (top == 4) {
            uint16_t q = LIGHT[k]; if (cubeskin) { float u = X + 0.5f - sx, v = Y + 0.5f - sy + H; int e = cubetile[(int)((u * ca + v * sa) / R * 15 + 32) & 31][(int)((-u * sa + v * ca) / R * 15 + 32) & 31]; if (e) q = e == 1 ? mix(LAND[k], SIDE[k], 14) : TCOL[e]; }
            px(c, X, Y, q, t); continue;
        } if (s1 == 4) { px(c, X, Y, SIDE[k], t); continue; } if (s2 == 4) { px(c, X, Y, mid, t); continue; }
        if (sh) px(c, X, Y, INKD, sh * t / 24);
        if (s1) px(c, X, Y, SIDE[k], s1 * t / 4);
        if (s2) px(c, X, Y, mid, s2 * t / (4 - s1));
        if (top) px(c, X, Y, LIGHT[k], top * t / (4 - s1 - s2));
    }
}
static void skull(Cv *c, int x, int y, uint16_t bone, uint16_t hole) {
    pill(c, x, y, 14, 11, 6, bone, 32); rect(c, x + 3, y + 10, 8, 4, bone, 32);
    pill(c, x + 2, y + 4, 4, 4, 2, hole, 32); pill(c, x + 8, y + 4, 4, 4, 2, hole, 32);
    rect(c, x + 5, y + 11, 1, 3, hole, 32); rect(c, x + 8, y + 11, 1, 3, hole, 32);
}
// ---------- nametags and +% popups: placed so they never touch the HUD, the screen edge or each other ----------
typedef struct { int x, y, w, h; } Rc;
static int ui_bad;             // placement mistakes, checked by the PC test
#define RIBW 164              // width of the 1st place ribbon
static Rc zone[5]; static int nzone;
static int meet(Rc a, Rc b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }
static int is_free(Rc r) {
    if (r.x < SAFE || r.y < SAFE || r.x + r.w > 400 - SAFE || r.y + r.h > 240 - SAFE) return 0;
    for (int i = 0; i < nzone; i++) if (meet(r, zone[i])) return 0; return 1;
}
static void set_zones(int rank) {
    Rc l = {0, 0, SAFE + 112, SAFE + 66}, r = {398 - RIBW, 0, RIBW + 2, 68}, r4 = {419 - RIBW, 60, RIBW, rank > 4 ? 42 : 32}, m = {90, 202, 220, 38}, dead = {56, 70, 288, 148}, ps = {88, 90, 224, 60};
    nzone = 0; zone[nzone++] = l; if (state != DEAD) zone[nzone++] = r; if (state != DEAD && rank > 3) zone[nzone++] = r4;
    if (feedt && state == PLAY) zone[nzone++] = m; if (state == PAUSE) zone[nzone++] = ps; if (state == DEAD && stt > 20) zone[nzone++] = dead;
}
static void nametag(Cv *c, int i, float fx, float fy) {
    int x = (int)fx, y = (int)fy; if (x < 0 || x >= 400 || y < 0 || y >= 240) return;       // cube is off screen: no floating name
    for (int k = 0; k < nzone; k++) { Rc q = {x - 4, y - 8, 8, 12}; if (meet(q, zone[k])) return; }       // cube is behind a panel: no name either
    const char *s = P[i].name; int w = textw(&F_small, s) + 2, h = F_small.h, tx = imax(SAFE, imin(400 - SAFE - w, x - w / 2));
    Rc up = {tx, y - 35, w, h}, dn = {tx, y + 13, w, h}, r; int below = 0;
    if (is_free(up)) r = up; else if (is_free(dn)) { r = dn; below = 1; } else return;          // under the HUD: hide it
    uint16_t ink = mix(INK[P[i].color], INKD, 18); halo(c, &F_small, r.x + w / 2, r.y, s, ink, 32);
    if (i) return;
    Rc prev = r; int up2 = !below;                                                              // popups queue outward from the nametag
    for (int k = 0, slot = 0; k < 8 && slot < 3; k++) if (pops[k].t) {
        int pw = textw(&F_med, pops[k].s) + 2, ph = F_med.h, py = up2 ? prev.y - ph - 2 : prev.y + prev.h + 2; Rc q = {imax(SAFE, imin(400 - SAFE - pw, x - pw / 2)), py, pw, ph};
        if (!is_free(q)) { if (slot || !up2) break; up2 = 0; q.y = imax(y + 14, r.y + (below ? r.h + 2 : 0)); if (!is_free(q)) break; }
        if (meet(q, r) || meet(q, prev)) ui_bad++;
        halo(c, &F_med, q.x + pw / 2, q.y, pops[k].s, mix(INK[P[0].color], INKD, 14), imin(32, pops[k].t * 2)); prev = q; slot++;
    }
}
static void ribbon(Cv *c, int y, int w, int who, int rank) {
    char b[48], q[16]; int k = P[who].color, x = 400 - w; fmt_pct(q, P[who].cells); snprintf(b, sizeof b, "%d- %s %s", rank, q, P[who].name);
    pill(c, x - 1, y - 1, w + 12, 21, 9, WHITE, 32); pill(c, x, y + 2, w + 12, 17, 8, SIDE[k], 32); pill(c, x, y, w + 12, 17, 8, LAND[k], 32); fit(&F_small, b, w - PAD - SAFE);
    text(c, &F_small, x + PAD, y + 1, b, on(LAND[k]), 32);
}
static void shield(Cv *c, int x, int y, uint16_t col) {
    pill(c, x, y, 13, 8, 2, INKD, 32); for (int j = 0; j < 8; j++) rect(c, x + j * 6 / 8, y + 6 + j, 13 - 2 * (j * 6 / 8), 1, INKD, 32);
    rect(c, x + 2, y + 2, 9, 5, col, 32); for (int j = 0; j < 5; j++) rect(c, x + 2 + j, y + 7 + j, 9 - 2 * j, 1, col, 32);
}
static uint16_t tint(int i, int sel) {       // map color of a country
    uint16_t q = has(i) ? mix(LAND[sv.color], WHITE, (i * 7) % 3 * 3) : mix(HEX(0xFFF6DC), HEX(0xE6D3A4), (i * 5) % 4 * 6);
    if (sel) q = mix(q, has(i) ? WHITE : HEX(0xFF8A3C), 14 + (int)(8 * sinf(frame * 0.12f))); return q;
}
static const char *RANKS[] = {"ROOKIE", "FOLDER", "CUTTER", "CRAFTER", "CAPTAIN", "CHAMPION", "LEGEND", "PAPER KING"};
static int rank_now(float *part) {       // worked out from saved stats: kills, matches, best scores and countries
    static const int T[9] = {0, 30, 100, 250, 500, 900, 1500, 2400, 2401}; int xp = (int)(sv.kills * 5 + sv.games * 3) + nconq() * 25, k = 0;
    for (int i = 0; i < 3; i++) xp += (int)(sv.best[i] * 400.0f / 463000.0f);
    while (k < 7 && xp >= T[k + 1]) k++; *part = k == 7 ? 1 : (xp - T[k]) / (float)(T[k + 1] - T[k]); return k;
}
static void bar(Cv *c, int x, int y, int w, float f) { pill(c, x, y, w, 12, 6, INKD, 32); if (f > 0) { int q = imax(9, (int)((w - 4) * (f > 1 ? 1 : f))); pill(c, x + 2, y + 2, q, 8, 4, GOLD, 32); rect(c, x + 6, y + 3, imax(0, q - 8), 2, HEX(0xFFE27A), 32); } }
static void stat_pill(Cv *c, int y, const char *s, int ic) {
    int w = textw(&F_small, s) + 40, x = 400 - SAFE - w; pill(c, x + 8, y + 2, w - 8, 20, 10, INKD, 9); pill(c, x + 8, y, w - 8, 20, 10, CARD, 32); text(c, &F_small, x + 30, y + 3, s, INKD, 32);
    pill(c, x - 1, y - 2, 25, 25, 12, WHITE, 32); pill(c, x + 1, y, 21, 21, 10, ic ? HEX(0x1668DC) : HEX(0x7A3FD0), 32); if (ic) icon(c, IC_GLOBE, (float)x + 11, (float)y + 10, 8); else skull(c, x + 4, y + 4, WHITE, HEX(0x7A3FD0));
}
static void button(Cv *c, int x, int y, int w, int h, const char *s, uint16_t col, char key);
// ---------- other games: pictures from data/ads.bin, downloads from dl.c ----------
#define ABW 224
#define ABH 112
void game_set_ads(const void *d, unsigned n) { if (n >= (unsigned)NADS * (AIC * AIC * 2 + ABW * ABH * 3)) adart = (const uint8_t *)d; }
static const uint8_t *adpic(int i) { return adart + i * (AIC * AIC * 2 + ABW * ABH * 3); }
static void ad_icon(Cv *c, int i, int x, int y) {
    pill(c, x - 2, y - 2, AIC + 4, AIC + 4, 8, WHITE, 32); if (!adart) return; const uint16_t *q = (const uint16_t *)(const void *)adpic(i);
    for (int u = 0; u < AIC; u++) for (int v = 0; v < AIC; v++) { int a = u < 3 ? 3 - u : u > AIC - 4 ? u - AIC + 4 : 0, b = v < 3 ? 3 - v : v > AIC - 4 ? v - AIC + 4 : 0; if (a + b < 4) px(c, x + u, y + v, q[u * AIC + AIC - 1 - v], 32); }
}
static void ad_banner(Cv *c, int i, int x, int y) {
    if (!adart) return; const uint16_t *q = (const uint16_t *)(const void *)(adpic(i) + AIC * AIC * 2); const uint8_t *al = adpic(i) + AIC * AIC * 2 + ABW * ABH * 2;
    for (int u = 0; u < ABW; u++) for (int v = 0; v < ABH; v++) { int k = u * ABH + ABH - 1 - v; if (al[k] > 7) px(c, x + u, y + v, q[k], (al[k] + 7) >> 3); }
}
static void fmt_mb(char *b, int mb10) { unsigned m = (unsigned)mb10 % 100000; if (m < 100) snprintf(b, 16, "%u.%u MB", m / 10, m % 10); else snprintf(b, 16, "%u MB", m / 10); }
static void draw_ads_top(Cv *c) {
    const Ad *a = &ADS[adsel]; char b[96], m[16]; backdrop(c); pill(c, 74, 34, 252, 138, 18, INKD, 9); pill(c, 74, 30, 252, 138, 18, WHITE, 32); pill(c, 78, 34, 244, 130, 15, HEX(0x0E4FB4), 32); pill(c, 78, 34, 244, 64, 15, HEX(0x2B7BE4), 32); rect(c, 78, 80, 244, 40, HEX(0x1C65CC), 32);
    ad_banner(c, adsel, 88, 46); banner(c, 200, 10, 200, 28, "MORE GAMES", HEX(0xF0413C), WHITE);
    pill(c, 40, 178, 320, 56, 14, INKD, 9); pill(c, 40, 175, 320, 56, 14, CARD, 32); text(c, &F_med, 54, 178, a->name, INKD, 32); snprintf(b, sizeof b, "by %s", a->by); text(c, &F_small, 54, 206, b, LABEL, 32); int bw = textw(&F_small, b); fmt_mb(m, a->mb10); snprintf(b, sizeof b, "%s", adown[adsel] ? "Installed" : m); int w = textw(&F_small, b) + 18; pill(c, 350 - w, 204, w, 19, 9, adown[adsel] ? GO : TRAY, 32); ctext(c, &F_small, 350 - w / 2, 205, b, adown[adsel] ? WHITE : INKD, 32); if (54 + bw > 346 - w) ui_overflow++;
}
static void draw_ads_bot(Cv *c) {
    const Ad *a = &ADS[adsel]; char b[96], m[16], g[16]; card(c, 6, 6, 308, 168);
    for (int i = 0; i < NADS; i++) { int x = ADX(i), y = 16; pill(c, x - 4, y - 4, AIC + 8, AIC + 8, 10, i == adsel ? INKD : EDGE, 32); ad_icon(c, i, x, y); if (adown[i]) { pill(c, x + 24, y + 26, 16, 16, 8, WHITE, 32); pill(c, x + 26, y + 28, 12, 12, 6, GO, 32); } }
    ctext(c, &F_med, 160, 62, a->name, INKD, 32);
    if (dl_state >= DL_CONNECT && adrun == adsel) {
        float f = dl_size ? dl_got / (float)dl_size : 0; fmt_mb(g, (int)(dl_got / 104858)); fmt_mb(m, (int)(dl_size / 104858));
        if (dl_state == DL_ERROR) snprintf(b, sizeof b, "%s", dl_err); else if (dl_state == DL_DONE) snprintf(b, sizeof b, "Installed! It's on your HOME Menu"); else if (dl_state == DL_CONNECT) snprintf(b, sizeof b, "Connecting to GitHub..."); else if (dl_state == DL_FINISH) snprintf(b, sizeof b, "Finishing up..."); else snprintf(b, sizeof b, "%s of %s  -  keep the lid open", g, m);
        if (dl_state != DL_ERROR) { pill(c, 40, 88, 240, 16, 8, INKD, 32); int q = dl_state == DL_DONE || dl_state == DL_FINISH ? 236 : (int)(236 * f); if (q > 12) pill(c, 42, 90, q, 12, 6, dl_state == DL_DONE ? HEX(0x47D15A) : GOLD, 32); }
        ctext(c, &F_small, 160, dl_state == DL_ERROR ? 92 : 107, b, dl_state == DL_ERROR ? STOP : LABEL, 32); if (textw(&F_small, b) > 296) ui_overflow++;
        if (ad_busy()) button(c, 80, 124, 160, 42, "Cancel", STOP, 'B'); else if (dl_state == DL_DONE) button(c, 60, 124, 200, 42, "Play now", GO, 'A'); else button(c, 60, 124, 200, 42, "Try again", GO, 'A');
        return;
    }
    if (adask) { fmt_mb(m, a->mb10); snprintf(b, sizeof b, "Download and install it? About %s", m); ctext(c, &F_small, 160, 88, b, INKD, 32); ctext(c, &F_small, 160, 104, "It comes from GitHub over Wi-Fi", LABEL, 32); button(c, 18, 124, 138, 42, "Yes", GO, 'A'); button(c, 164, 124, 138, 42, "No", STOP, 'B'); return; }
    ctext(c, &F_small, 160, 88, adown[adsel] ? "You have this one!" : a->line, LABEL, 32);
    if (adown[adsel]) { button(c, 18, 116, 138, 46, "Play", GO, 'A'); button(c, 164, 116, 138, 46, "Update", INFO, 'Y'); } else button(c, 60, 116, 200, 46, "Download", GO, 'A');
}
static uint16_t homebuf[2][400 * 240]; static int homedrawn[2] = {-9, -9}, hometab;
static void draw_home_top(Cv *c) {
    char b[48]; int k = sv.color, l, best = best_saved(&l); float part; int rk = rank_now(&part);
    if (title_pic) { if (!title_ok) make_title(); memcpy(c->p, title_buf, sizeof title_buf); } else { backdrop(c); ctext(c, &F_big, 126, 50, "PAPER 3DS", WHITE, 32); }
    cubeskin = sv.skin; cubetile = tile[sv.skin]; for (int i = 0; i < 9; i++) pill(c, 270 + i * 3, 110 + i, 100 - i * 6, 26 - i * 2, 13 - i, INKD, 2);
    cubeh = 11.5f; cube(c, 320, 114 + 2 * sinf(frame * 0.05f), frame * 0.02f, k, 32, 3.1f); cubeskin = 0; cubeh = 7;
    snprintf(b, sizeof b, "%u", (unsigned)sv.kills); stat_pill(c, SAFE, b, 0); if (nctry) { snprintf(b, sizeof b, "%d / %d", nconq(), nctry); stat_pill(c, SAFE + 25, b, 1); }
    // player card
    pill(c, 60, 146, 280, 90, 14, WHITE, 11); pill(c, 72, 151, 256, 22, 11, CARD, 32); pill(c, 71, 150, 24, 24, 12, WHITE, 32); pill(c, 73, 152, 20, 20, 10, SIDE[k], 32); pill(c, 73, 152, 20, 17, 8, LAND[k], 32);
    text(c, &F_med, 102, 152, sv.name, INKD, 32); for (int q = 0; q < 8; q++) rect(c, 308 + q, 166 - q, 3, 3, q > 5 ? LABEL : HEX(0x8DA3CC), 32);
    static const uint32_t RC[8] = {0x44629F, 0x1668DC, 0x139A3C, 0x0A8F8F, 0x7A3FD0, 0xC0308A, 0xD9480F, 0xB8860B};
    snprintf(b, sizeof b, best ? "Best Score (%s)" : "Best Score", LV[l]); text(c, &F_small, 76, 177, b, INKD, 32); if (best) fmt_pct(b, best); else strcpy(b, "No runs yet"); int w = textw(&F_small, b) + 16; pill(c, 324 - w, 176, w, 19, 6, CARD, 32); ctext(c, &F_small, 324 - w / 2, 177, b, INKD, 32);
    bar(c, 72, 192, 256, sqrtf(best / 453646.0f));
    text(c, &F_small, 76, 206, "Rank", INKD, 32); w = textw(&F_small, RANKS[rk]) + 20; pill(c, 324 - w, 205, w, 19, 6, HEX(RC[rk]), 32); ctext(c, &F_small, 324 - w / 2, 206, RANKS[rk], WHITE, 32); bar(c, 72, 221, 256, part);
}
static void draw_map_top(Cv *c) {
    int px0 = (int)floorf(wcx * 2) - 200, py0 = (int)floorf(wcy * 2) - 122; py0 = imax(-44, imin(MH * 2 - 240 + 56, py0)); int cx0 = (px0 >> 1) - 2, cy0 = (py0 >> 1) - 2;
    uint16_t col[256], edge[256], sea = HEX(0x35B4EE), rim = HEX(0x1E86CC); for (int i = 0; i < nctry; i++) { col[i + 1] = tint(i, i == sv.sel); edge[i + 1] = mix(col[i + 1], has(i) ? INKD : HEX(0x8A6A2C), 14); }
    for (int i = 0; i < CW; i++) {
        int x = (cx0 + i + MW * 2) % MW, xl = (x + MW - 1) % MW, last = 0, ago = 9;
        for (int j = -3; j < CH; j++) {
            int y = cy0 + j, v = y >= 0 && y < MH ? WM(x, y) : 0; uint16_t q = sea;
            if (v) { int a = y > 0 ? WM(x, y - 1) : v, b = WM(xl, y); q = (a && a != v) || (b && b != v) ? edge[v] : col[v]; last = v; ago = 0; }
            else if (last && ago < 2) { q = ago ? rim : edge[last]; ago++; }
            if (j >= 0) cc[i][j] = q;
        }
    }
    blow_up(c, px0, py0, cx0, cy0, 1);
    int k = sv.sel, x = ctry[k].x * 2 - px0, y = ctry[k].y * 2 - py0 - 2 - (int)(3 * fabsf(sinf(frame * 0.07f)));       // the pin
    for (int j = 0; j < 14; j++) rect(c, x - j * 9 / 14, y - j, 1 + j * 18 / 14, 1, has(k) ? GO : STOP, 32);
    pill(c, x - 13, y - 34, 27, 27, 13, WHITE, 32); pill(c, x - 11, y - 32, 23, 23, 11, has(k) ? GO : STOP, 32); pill(c, x - 9, y - 30, 19, 19, 9, HEX(0xDFF4FF), 32); cube(c, (float)x, (float)y - 18, 0.6f, sv.color, 32, 0.72f);
    char b[64]; int n = nconq(), w;
    snprintf(b, sizeof b, "%s", n == nctry ? "You conquered the whole world!" : has(k) ? "Already yours! Pick another country" : "Choose a country to conquer!"); w = textw(&F_small, b) + 28;
    pill(c, 200 - w / 2, SAFE + 2, w, 22, 11, INKD, 10); pill(c, 200 - w / 2, SAFE, w, 22, 11, CARD, 32); ctext(c, &F_small, 200, SAFE + 4, b, INKD, 32);
    card(c, 60, 184, 280, 48); text(c, &F_med, 72, 187, ctry[k].name, INKD, 32); if (textw(&F_med, ctry[k].name) > 210) ui_overflow++;
    for (int i = 0; i < 3; i++) shield(c, 284 + i * 16, 190, i < ctry[k].tier ? (has(k) ? GO : GOLD) : OFFC);
    if (has(k)) { pill(c, 72, 209, 92, 17, 8, GO, 32); ctext(c, &F_small, 118, 210, "Conquered", WHITE, 32); }
    else { snprintf(b, sizeof b, "Fill %d%% or beat %d defenders", GOALS[ctry[k].tier], defenders(k)); text(c, &F_small, 72, 210, b, LABEL, 32); }
}
void game_draw_top(uint16_t *fb) {
    Cv cv = {fb, 400}, *c = &cv; char b[64];
    if (state == TITLE) {       // the two screens take turns redrawing, so the menu stays light
        if (!(frame & 1) || frame - homedrawn[0] > 1) { if (tab == 3) draw_ads_top(c); else draw_home_top(c); memcpy(homebuf[0], fb, sizeof homebuf[0]); homedrawn[0] = frame; } else memcpy(fb, homebuf[0], sizeof homebuf[0]);
        return;
    }
    if (state == WORLD) { draw_map_top(c); return; }
    draw_world(c);
    int ox = (int)floorf(camx) - 200, oy = (int)floorf(camy) - 120;
    for (int i = 0; i < 96; i++) if (bits[i].t) { int s = bits[i].t > 12 ? 3 : 2; rect(c, (int)bits[i].x - ox, (int)bits[i].y - oy, s, s, bits[i].c, 32); }
    for (int i = nplayers - 1; i >= 0; i--) {
        Player *p = &P[i]; if (!p->alive) continue; float x = p->x * 2 - ox, y = p->y * 2 - oy; if (x < -30 || x > 430 || y < -30 || y > 270) continue;
        cube(c, x, y, p->a, p->color, p->wait && (p->wait & 8) ? 18 : 32, 1);
    }
    int o[MAXP], n = ranked(o), mr = 0; for (int i = 0; i < n; i++) if (!o[i]) mr = i + 1;
    { set_zones(mr); for (int i = nplayers - 1; i >= 0; i--) if (P[i].alive) nametag(c, i, P[i].x * 2 - ox, P[i].y * 2 - oy); }
    int alive = P[0].alive, me = alive ? P[0].cells : deadcells, kl = alive ? P[0].kills : deadkills, k = sv.color, bst = conquest ? goal_cells(target) : imax((int)sv.best[sv.level], alive ? P[0].peak : deadcells);
    if (state == DEAD && stt > 20) rect(c, 0, 0, 400, 240, INKD, 7);
    // left: progress, best and kills in one card
    pill(c, SAFE, SAFE, 108, 62, 10, CARD, 29);
    pill(c, SAFE + 5, SAFE + 5, 98, 17, 8, OFFC, 32); pill(c, SAFE + 5, SAFE + 5, imax(16, imin(98, 98 * me / imax(bst, 1))), 17, 8, LAND[k], 32);
    fmt_pct(b, me); text(c, &F_small, SAFE + 5 + PAD, SAFE + 6, b, INKD, 32);
    if (conquest) snprintf(b, sizeof b, "GOAL %d%%", GOALS[ctry[target].tier]); else { strcpy(b, "BEST "); fmt_pct(b + 5, bst); } text(c, &F_small, SAFE + 7, SAFE + 24, b, LABEL, 32);
    skull(c, SAFE + 8, SAFE + 42, LABEL, CARD); snprintf(b, sizeof b, "x%d", kl); text(c, &F_med, SAFE + 28, SAFE + 40, b, INKD, 32);
    if (state != DEAD) {
        for (int i = 0; i < 3 && i < n; i++) ribbon(c, SAFE + i * 21, RIBW - i * 7, o[i], i + 1);
        if (mr == 4) ribbon(c, SAFE + 63, RIBW - 21, 0, mr);           // 4th simply follows 3rd
        if (mr > 4) {                                            // otherwise three dots stand for the ranks in between
            pill(c, 400 - 96, SAFE + 62, 34, 9, 4, CARD, 32); for (int i = 0; i < 3; i++) rect(c, 400 - 88 + i * 8, SAFE + 65, 3, 3, INKD, 32);
            ribbon(c, SAFE + 74, RIBW - 21, 0, mr);
        }
    }
    if (feedt && state == PLAY) { int W = textw(&F_med, feed) + 28; pill(c, 200 - W / 2, 208, W, 26, 13, CARD, imin(31, feedt)); ctext(c, &F_med, 200, 211, feed, INKD, imin(32, feedt)); }
    if (state == PAUSE) { rect(c, 0, 0, 400, 240, INKD, 10); banner(c, 200, 98, 210, 40, "PAUSED", INFO, WHITE); }
    if (state == DEAD && stt > 20) {
        card(c, 74, 84, 252, 128); banner(c, 200, 76, 284, 30, deadmsg, won || conquered ? GO : STOP, WHITE); pill(c, 92, 181, 216, 26, 10, TRAY, 32);
        fmt_pct(b, deadcells); ctext(c, &F_big, 200, 111, b, INKD, 32);
        if (conquest) { snprintf(b, sizeof b, "%s", ctry[target].name); int w = textw(&F_small, b) + 24; pill(c, 200 - w / 2, 157, w, 19, 9, conquered ? GOLD : OFFC, 32); ctext(c, &F_small, 200, 159, b, INKD, 32); }
        else if (newbest) { pill(c, 142, 157, 116, 19, 9, GOLD, 32); ctext(c, &F_small, 200, 159, "NEW BEST!", INKD, 32); }
        else { strcpy(b, "Best "); fmt_pct(b + 5, (int)sv.best[sv.level]); ctext(c, &F_med, 200, 156, b, LABEL, 32); }
        char q[16]; fmt_time(q, deadticks); snprintf(b, sizeof b, "Kills %d", deadkills); ctext(c, &F_med, 146, 184, b, INKD, 32); snprintf(b, sizeof b, "Time %s", q); ctext(c, &F_med, 254, 184, b, INKD, 32);
        rect(c, 199, 185, 2, 18, EDGE, 32);
    }
}

// ---------- bottom screen ----------
static uint16_t mapc[192][192]; static int mapcol;
static void button(Cv *c, int x, int y, int w, int h, const char *s, uint16_t col, char key) {
    pill(c, x, y + 1, w, h - 1, 13, EDGE, 32); pill(c, x, y, w, h - 2, 13, WHITE, 32); pill(c, x + 2, y + 4, w - 4, h - 8, 11, mix(col, INKD, 11), 32); pill(c, x + 2, y + 2, w - 4, h - 9, 11, col, 32);
    if (*s) rect(c, x + 13, y + 4, w - 26, 2, mix(col, WHITE, 9), 32);
    if (!key) { label(c, x, y, w, h - 3, s, on(col)); return; }
    int tw = textw(&F_med, s) + 27, l = x + (w - tw) / 2; if (tw > w - 2 * PAD) ui_overflow++;     // text + (A) centered together
    text(c, &F_med, l, y + (h - 3 - F_med.h) / 2, s, on(col), 32); badge(c, l + tw - 20, y + (h - 23) / 2, key, WHITE, mix(col, INKD, 10));
}
static void toggle(Cv *c, int x, int y, int w, int h, const char *s, int isOn) {      // name on the left, sliding switch on the right
    pill(c, x, y, w, h, 10, CARD, 32); text(c, &F_small, x + PAD, y + (h - F_small.h) / 2, s, INKD, 32); if (textw(&F_small, s) > w - 50) ui_overflow++;
    int sx = x + w - 40, sy = y + (h - 18) / 2; pill(c, sx, sy, 34, 18, 9, isOn ? GO : HEX(0x8DA3CC), 32); pill(c, isOn ? sx + 18 : sx + 2, sy + 2, 14, 14, 7, WHITE, 32);
    if (isOn) rect(c, sx + 8, sy + 5, 2, 8, WHITE, 32); else { pill(c, sx + 21, sy + 5, 8, 8, 4, WHITE, 32); pill(c, sx + 23, sy + 7, 4, 4, 2, HEX(0x8DA3CC), 32); }
}
// world position to radar pixel, held inside the ring with room for a marker of the given radius
static void radar(float wx, float wy, float ox, float oy, float room, int *x, int *y) {
    float u = (wx - MID) / 4 + ox, v = (wy - MID) / 4 + oy, r = dist(u, v), m = 95 - room; if (conquest) { u = u > m ? m : u < -m ? -m : u; v = v > m ? m : v < -m ? -m : v; } else if (r > m) { u *= m / r; v *= m / r; }
    *x = (int)floorf(104 + u); *y = (int)floorf(120 + v);
}
void game_draw_bottom(uint16_t *fb) {
    Cv cv = {fb, 320}, *c = &cv; char b[48]; const uint16_t bg = 1;
    if (state == TITLE && (frame & 1) == 0 && frame - homedrawn[1] <= 1 && hometab == tab) { memcpy(fb, homebuf[1], 320 * 480); return; }
    backdrop(c);      // bg marks 'outside the radar'
    if (state == TITLE) {
        int k = sv.color;
        if (tab == 0) {              // Skins
            card(c, 8, 8, 304, 166); ctext(c, &F_med, 160, 11, "DESIGN YOUR CUBE", INKD, 32);
            pill(c, 18, 34, 284, 66, 12, TRAY, 32);
            for (int i = 0; i < MAXP; i++) {
                int x = 36 + (i % 6) * 44, y = 38 + (i / 6) * 30, on_ = i == k;
                pill(c, x, y + 2, 28, 28, 14, EDGE, 32); pill(c, x, y, 28, 28, 14, on_ ? INKD : WHITE, 32); if (on_) pill(c, x + 2, y + 2, 24, 24, 12, WHITE, 32); pill(c, x + 4, y + 4, 20, 20, 10, LAND[i], 32);
                if (on_) { for (int q = 0; q < 4; q++) rect(c, x + 8 + q, y + 13 + q, 2, 3, on(LAND[i]), 32); for (int q = 0; q < 8; q++) rect(c, x + 11 + q, y + 16 - q, 2, 3, on(LAND[i]), 32); }
            }
            for (int i = 0; i < NSKIN; i++) {
                int x = 20 + i * 48, y = 106, on_ = i == sv.skin; pill(c, x - 1, y - 1, 42, 42, 10, on_ ? INKD : EDGE, 32); pill(c, x + 1, y + 1, 38, 38, 8, WHITE, 32);
                for (int u = 0; u < 34; u++) for (int v = 0; v < 34; v++) { if ((u < 2 || u > 31) && (v < 2 || v > 31)) continue; int e = tile[i][u & 31][v & 31]; px(c, x + 3 + u, y + 3 + v, e == 1 ? mix(LAND[k], SIDE[k], 20) : e ? TCOL[e] : LAND[k], 32); }
                ctext(c, &F_small, x + 20, y + 43, SKIN[i], on_ ? INKD : LABEL, 32); if (textw(&F_small, SKIN[i]) > 60) ui_overflow++;
            }
        } else if (tab == 2) {       // Settings
            card(c, 30, 12, 260, 158); ctext(c, &F_med, 160, 16, "SETTINGS", INKD, 32); pill(c, 42, 42, 236, 76, 12, TRAY, 32);
            toggle(c, 54, 47, 212, TOG_H, "Music", sv.music); toggle(c, 54, 83, 212, TOG_H, "Sound", sv.sfx);
            ctext(c, &F_small, 160, 124, "Steer: Circle Pad, D-Pad or touch", LABEL, 32); ctext(c, &F_small, 160, 140, "Made by CrazyCameraCatGamez", LABEL, 32);
        } else if (tab == 3) draw_ads_bot(c);
        else {                     // Home
            pill(c, 50, 10, 220, 30, 15, INKD, 9); pill(c, 50, 8, 220, 30, 15, CARD, 32); ctext(c, &F_med, 154, 12, sv.name, INKD, 32); for (int q = 0; q < 9; q++) rect(c, 246 + q, 26 - q, 3, 3, q > 6 ? LABEL : INKD, 32); rect(c, 244, 28, 2, 2, INKD, 32); badge(c, 56, 13, 'Y', EDGE, INKD);
            // the big gold button, gently breathing
            int r = 42 + (int)(1.6f * sinf(frame * 0.08f) + 0.5f), x = 160, y = 93;
            pill(c, x - r, y - r + 5, r * 2 + 1, r * 2 + 1, r, INKD, 9); pill(c, x - r, y - r, r * 2 + 1, r * 2 + 1, r, WHITE, 32); pill(c, x - r + 4, y - r + 4, r * 2 - 7, r * 2 - 7, r - 4, HEX(0xE59A00), 32); pill(c, x - r + 4, y - r + 4, r * 2 - 7, r * 2 - 12, r - 6, GOLD, 32);
            float p[6] = {x - 13, y - 22, x - 13, y + 18, x + 23, y - 2}; float q[6] = {p[0], p[1] + 3, p[2], p[3] + 3, p[4], p[5] + 3}; poly(c, q, 3, HEX(0xD08600), 32); poly(c, p, 3, WHITE, 32); badge(c, x + 22, y + 20, 'A', GO, WHITE);
            // side bubbles: color on the left, bots on the right, each with arrows
            for (int e = 0; e < 2; e++) {
                int X = e ? 220 : 12, bc = e ? 0 : 1; uint16_t m = bc ? HEX(0x1668DC) : HEX(0x8E45E0); float t0[6] = {e ? X + 8 : X + 80, 107, e ? X - 8 : X + 96, 127, e ? X + 26 : X + 62, 121};
                pill(c, X, 52, 88, 76, 16, INKD, 9); poly(c, t0, 3, WHITE, 32); pill(c, X, 49, 88, 76, 16, WHITE, 32); pill(c, X + 3, 52, 82, 70, 13, m, 32); pill(c, X + 3, 52, 82, 30, 13, mix(m, WHITE, 5), 32); rect(c, X + 3, 69, 82, 13, m, 32);
                ctext(c, &F_small, X + 44, 55, e ? "BOTS (X)" : "CUBE (L/R)", WHITE, 32); arrow(c, X - 6, 77, -1); arrow(c, X + 74, 77, 1);
            }
            cubeskin = sv.skin; cubetile = tile[sv.skin]; cubeh = 11.5f; cube(c, 56, 106, frame * 0.02f + 0.4f, k, 32, 1.6f); cubeskin = 0; cubeh = 7;
            for (int i = 0; i < 3; i++) shield(c, 240 + i * 16, 77, i <= sv.level ? GOLD : HEX(0x5B2BA0)); ctext(c, &F_med, 264, 97, LV[sv.level], WHITE, 32);
            // the ad: one of the other games, tap it to open the Games tab
            int k2 = ad_now(); const Ad *a = &ADS[k2]; pill(c, 10, 142, 300, 40, 11, INKD, 9); pill(c, 10, 139, 300, 41, 11, WHITE, 32); ad_icon(c, k2, 14, 141);
            text(c, &F_small, 58, 143, a->name, INKD, 32); int aw = textw(&F_small, a->name); pill(c, 63 + aw, 145, 20, 12, 3, GOLD, 32); ctext(c, &F_small, 73 + aw, 144, "Ad", INKD, 32); text(c, &F_small, 58, 159, a->line, LABEL, 32); if (58 + textw(&F_small, a->line) > 256) ui_overflow++;
            pill(c, 258, 146, 46, 27, 9, mix(GO, INKD, 10), 32); pill(c, 258, 145, 46, 25, 9, GO, 32); ctext(c, &F_small, 281, 151, adown[k2] ? "PLAY" : "GET", WHITE, 32);
        }
        // tab bar
        static const char *TN[5] = {"SKINS", "GAMES", "HOME", "WORLD", "SETUP"}; static const uint32_t TC[5] = {0xF0413C, 0xA25BF0, 0xFFB81C, 0x1FB6E8, 0x8FA0C4}; static const int TI[5] = {IC_SHIRT, IC_PAD, IC_HOME, IC_GLOBE, IC_GEAR};
        rect(c, 0, 196, 320, 44, CARD, 32); rect(c, 0, 194, 320, 2, EDGE, 32);
        for (int i = 0; i < 5; i++) {
            int x = i * 64 + 3, on_ = i == POS[tab], y = on_ ? 184 : 199, h = on_ ? 58 : 38; pill(c, x, y + 2, 58, h, 9, INKD, on_ ? 9 : 6); pill(c, x, y, 58, h, 9, WHITE, 32);
            uint16_t m = on_ ? HEX(0x149CF5) : HEX(0x0E4FB4); pill(c, x + 2, y + 2, 54, on_ ? 60 : 34, 8, m, 32); if (!on_) pill(c, x + 2, y + 2, 54, 14, 7, mix(m, WHITE, 4), 32);
            float ix = x + 29, iy = on_ ? 201 : 218; hexbadge(c, ix, iy, on_ ? 19 : 15, HEX(TC[i])); icon(c, TI[i], ix, iy, on_ ? 9 : 7.5f); if (on_) ctext(c, &F_small, x + 29, 224, TN[i], WHITE, 32);
        }
        memcpy(homebuf[1], fb, 320 * 480); homedrawn[1] = frame; hometab = tab;
        return;
    }
    if (state == WORLD) {
        static uint16_t mini[320 * 145];     // [x * 145 + (144 - y)], rebuilt only when something changes
        if (mapdirty) { mapdirty = 0; for (int x = 0; x < 320; x++) for (int y = 0; y < 145; y++) { int v = WM(x * 3 + 1, y * 3 + 1); if (!v) v = WM(x * 3 + 2, y * 3 + 2); mini[x * 145 + 144 - y] = v ? tint(v - 1, 0) : HEX(0x35B4EE); } }
        int n = nconq(); text(c, &F_med, 10, 4, "World map", WHITE, 32); snprintf(b, sizeof b, "%d / %d", n, nctry); int w = textw(&F_small, b) + 22; pill(c, 312 - w, 5, w, 20, 10, INKD, 32); ctext(c, &F_small, 312 - w / 2, 8, b, GOLD, 32);
        rect(c, 0, 28, 320, 149, WHITE, 32); for (int x = 0; x < 320; x++) memcpy(&fb[x * 240 + 239 - 30 - 144], &mini[x * 145], 145 * 2);
        int vx = (int)(wcx / 3) - 33, vy = 30 + imax(-7, imin(145 - 40 + 9, (int)(wcy / 3) - 20)), sx = ctry[sv.sel].x / 3, sy = 30 + ctry[sv.sel].y / 3, r = 5 + ((frame / 16) & 1);
        int y0 = imax(30, vy), y1 = imin(174, vy + 40); for (int e = 0; e < 67; e++) { int x = (vx + e + 320) % 320; if (vy >= 30) px(c, x, y0, WHITE, 24); if (vy + 40 <= 174) px(c, x, y1, WHITE, 24); } rect(c, (vx + 320) % 320, y0, 1, y1 - y0, WHITE, 24); rect(c, (vx + 66 + 320) % 320, y0, 1, y1 - y0, WHITE, 24);
        pill(c, sx - r - 1, sy - r - 1, r * 2 + 3, r * 2 + 3, r + 1, INKD, 32); pill(c, sx - r + 1, sy - r + 1, r * 2 - 1, r * 2 - 1, r, WHITE, 32); pill(c, sx - 2, sy - 2, 5, 5, 2, STOP, 32);
        button(c, 8, 186, 98, BTN_H, "Back", INFO, 'B'); button(c, 112, 186, 200, BTN_H, has(sv.sel) ? "Play again" : "Conquer!", GO, 'A'); return;
    }
    if (state == PAUSE) {
        button(c, 57, 52, 206, BTN_H, "Keep playing", GO, 'A'); toggle(c, 57, 105, TOG_W, TOG_H, "Music", sv.music); toggle(c, 163, 105, TOG_W, TOG_H, "Sound", sv.sfx);
        button(c, 57, 142, 206, BTN_H, "Quit", STOP, 'B'); return;
    }
    if (state == DEAD) {
        // columns: navy rank tag | color | name | percent lined up on the right. Your own run is always the last row, in gold
        int o[MAXP], n = 0, all[MAXP], na = ranked(all); for (int i = 0; i < na; i++) if (all[i]) o[n++] = all[i]; banner(c, 160, 4, 190, 26, conquered ? "Victory!" : "Leaderboard", WHITE, INKD);
        if (conquered) { snprintf(b, sizeof b, "%s is yours!", ctry[target].name); label(c, 20, 44, 280, 28, b, WHITE); snprintf(b, sizeof b, "%d of %d countries conquered", nconq(), nctry); ctext(c, &F_small, 160, 74, b, WHITE, 32); pill(c, 60, 93, 200, 12, 6, INKD, 32); pill(c, 62, 95, imax(8, 196 * nconq() / nctry), 8, 4, GOLD, 32); }
        for (int i = 0; i < 5; i++) {
            int you = i == 4, y = 37 + i * 19; if (!you && i >= n) continue; if (conquered && !you) continue; int k = you ? sv.color : P[o[i]].color;
            pill(c, 30, y + 1, 260, 17, 8, INKD, 10); pill(c, 30, y, 260, 17, 8, you ? GOLD : WHITE, 32);
            pill(c, 30, y, 56, 17, 8, you ? HEX(0xF08A00) : INKD, 32); if (you) strcpy(b, "You"); else snprintf(b, sizeof b, "#%d", i + 1);
            text(c, &F_small, 30 + PAD, y + 1, b, you ? INKD : WHITE, 32); pill(c, 69, y + 1, 15, 15, 7, WHITE, 32); pill(c, 71, y + 3, 11, 11, 5, LAND[k], 32);
            snprintf(b, sizeof b, "%s", you ? sv.name : P[o[i]].name); fit(&F_small, b, 130); text(c, &F_small, 96, y + 1, b, INKD, 32);
            fmt_pct(b, you ? deadcells : P[o[i]].cells); text(c, &F_small, 290 - PAD - textw(&F_small, b), y + 1, b, INKD, 32);
        }
        button(c, 30, 138, 260, BTN_H, conquered ? "World map" : conquest ? "Try again" : "Play again", GO, 'A'); button(c, 30, 188, 260, BTN_H, conquest && !conquered ? "World map" : "Main menu", INFO, 'B'); return;
    }
    // round minimap, a quarter of it refreshed every frame
    for (int n = mapfull ? 192 : 48; n > 0; n--, mapcol = (mapcol + 1) % 192) for (int y = 0; y < 192; y++) {
        int k = (mapcol * 4 + 2) * S + y * 4 + 2, v = own[k], t = trl[k]; if (!t) t = trl[k + 1]; if (!t) t = trl[k - S];
        uint16_t q = v == OUT ? (conquest ? HEX(0x35B4EE) : bg) : v && v <= MAXP ? LAND[P[v - 1].color] : HEX(0xFBFFFE); if (t && t <= MAXP && v != OUT) q = mix(q, LAND[P[t - 1].color], 22); mapc[mapcol][191 - y] = q;
    }
    mapfull = 0; if (conquest) pill(c, 5, 21, 198, 198, 8, WHITE, 32); else { pill(c, 5, 21, 199, 199, 99, WHITE, 32); pill(c, 7, 23, 195, 195, 97, INKD, 32); pill(c, 8, 24, 193, 193, 96, HEX(0xFBFFFE), 32); }
    for (int x = 0; x < 192; x++) for (int y = 0; y < 192; y++) { uint16_t q = mapc[x][191 - y]; if (q != bg) fb[(x + 8) * 240 + 239 - (y + 24)] = q; }
    for (int i = nplayers - 1; i > 0; i--) if (P[i].alive) { int x, y; radar(P[i].x, P[i].y, 0, 0, 3, &x, &y); pill(c, x - 2, y - 2, 5, 5, 2, INKD, 32); px(c, x, y, LAND[P[i].color], 32); }
    if (P[0].alive) {       // you: a pulsing ring, plus a dot showing which way you are heading
        int x, y, hx, hy, r = 5 + ((frame / 16) & 1); radar(P[0].x, P[0].y, 0, 0, 9, &x, &y); radar(P[0].x, P[0].y, cosf(P[0].a) * 9, sinf(P[0].a) * 9, 4, &hx, &hy);
        pill(c, hx - 2, hy - 2, 5, 5, 2, INKD, 32); pill(c, x - r - 1, y - r - 1, r * 2 + 3, r * 2 + 3, r + 1, INKD, 32); pill(c, x - r + 1, y - r + 1, r * 2 - 1, r * 2 - 1, r, WHITE, 32); pill(c, x - 2, y - 2, 5, 5, 2, LAND[sv.color], 32);
        if (!conquest && dist(P[0].x - MID, P[0].y - MID) > RAD - 14) {       // touching the edge of the map: that part of the ring lights up
            float a = atan2f(P[0].y - MID, P[0].x - MID); for (int k = -14; k <= 14; k++) for (int q = 0; q < 2; q++) px(c, (int)(104 + cosf(a + k * 0.01f) * (97 + q)), (int)(120 + sinf(a + k * 0.01f) * (97 + q)), HEX(0xFFB000), 32);
        }
    }
    int o[MAXP], n = ranked(o), mr = 0; for (int i = 0; i < n; i++) if (!o[i]) mr = i + 1;
    card(c, BX, 8, 100, 171);
    ctext(c, &F_small, BX + 50, 16, conquest ? "DEFENDERS" : "RANK", LABEL, 32); snprintf(b, sizeof b, "%d", conquest ? n - P[0].alive : mr); ctext(c, &F_big, BX + 50, 30, b, INKD, 32);
    snprintf(b, sizeof b, conquest ? "of %d left" : "of %d", conquest ? nplayers - 1 : n); ctext(c, &F_small, BX + 50, 70, b, LABEL, 32);
    rect(c, BX + 12, 91, 76, 1, OFFC, 32); ctext(c, &F_small, BX + 50, 96, "TIME", LABEL, 32); fmt_time(b, P[0].ticks); ctext(c, &F_med, BX + 50, 111, b, INKD, 32);
    rect(c, BX + 12, 136, 76, 1, OFFC, 32); ctext(c, &F_small, BX + 50, 141, "KILLS", LABEL, 32); snprintf(b, sizeof b, "%d", P[0].kills); ctext(c, &F_med, BX + 50, 156, b, INKD, 32);
    // two lines, same 5 px above and below
    button(c, BX, 186, 100, BTN_H, "", INFO, 0); ctext(c, &F_med, BX + 50, 190, "Pause", WHITE, 32); ctext(c, &F_small, BX + 50, 208, "START", WHITE, 32);
}
