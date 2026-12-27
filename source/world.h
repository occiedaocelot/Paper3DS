// Paper 3DS - the rules and the bots (no drawing in here)
#ifndef WORLD_H
#define WORLD_H
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#define S 768               // map grid, 1 cell = 2 screen pixels
#define MID 384.0f
#define RAD 380.0f          // round map
#define MAXP 12             // you + 11 bots
#define OUT 255             // outside the round map
#define GHOST 32            // land of somebody who just died, fading away
#define SPEED 0.80f         // cells per tick (60 ticks a second)
#define TURN 0.105f         // radians per tick
#define TR 3                // trail half width in cells
#define BASE 23             // starting circle radius
#define MAXPT 3000
#define PI2 6.2831853f

enum { WHY_CUT, WHY_SELF, WHY_CRASH, WHY_LAND };
typedef struct { int x0, y0, x1, y1; } Box;
typedef struct {
    char name[14]; int color, alive, wait, respawn, ghost;
    float x, y, a, want;            // position (cells), heading, heading we are turning to
    int cells, peak, kills, ticks;
    Box lb, tb;                     // land and trail bounding boxes
    int n; float tx[MAXPT], ty[MAXPT];  // trail
    float homed;                    // rough distance home
    // bot brain
    int leg, think, hunt, side; float wx[2], wy[2]; float daring, aggro, exita;
} Player;

static Player P[MAXP];
static uint8_t own[S * S], trl[S * S], mask[S * S];   // [x * S + y]
static int total, level = 2, autopilot, nplayers = MAXP;
static int conquest;                                  // 1 = fighting over a country: walls follow its border, defenders work together and don't come back

// ---- data/world.bin: 175 countries, a world map and one arena each (made by tools/make_world.py) ----
static int hunters = 1;                               // how many defenders may chase your trail at once
#define MW 960
#define MH 436
typedef struct { char name[28]; uint8_t tier, pad[3]; uint16_t x, y; uint32_t area, off; } Country;   // 44 bytes in the file
static Country ctry[250]; static int nctry; static const uint8_t *wd; static uint8_t wmap[MW * MH];     // stored in columns, the way the 3DS screen is drawn
#define WM(x, y) wmap[(x) * MH + (y)]
static unsigned rd(const uint8_t *p, int n) { unsigned v = 0; while (n--) v = v << 8 | p[n]; return v; }
static void world_data(const uint8_t *d, unsigned size) {
    if (!d || size < 100 || memcmp(d, "PWLD", 4) || rd(d + 6, 2) != MW || rd(d + 8, 2) != MH) return;
    int n = (int)rd(d + 4, 2); if (n > 250) return; const uint8_t *p = d + 12;
    for (int i = 0; i < n; i++, p += 44) { Country *c = &ctry[i]; memcpy(c->name, p, 27); c->name[27] = 0; c->tier = p[28]; c->x = (uint16_t)rd(p + 30, 2); c->y = (uint16_t)rd(p + 32, 2); c->area = rd(p + 36, 4); c->off = rd(p + 40, 4); }
    unsigned len = rd(p, 4), k = 0; p += 4; for (unsigned i = 0; i + 1 < len; i += 2) for (int j = p[i + 1]; j-- && k < MW * MH; k++) WM(k % MW, k / MW) = p[i];
    wd = d; nctry = n;
}
static void arena(int i) {
    const uint8_t *p = wd + ctry[i].off; memset(own, OUT, sizeof own); total = 0;
    for (int x = 0; x < S; x++) for (int n = *p++; n--; p += 4) { int a = (int)rd(p, 2), b = (int)rd(p + 2, 2); if (b > S) b = S; memset(own + x * S + a, 0, (size_t)(b - a)); total += b - a; }
}

typedef struct { int type, who, by, why, n; float x, y; } Event;
enum { EV_CAPTURE, EV_DEATH };
static Event evs[64]; static int nev;
static void ev(int t, int who, int by, int why, int n) {
    if (nev < 64) { Event e = {t, who, by, why, n, P[who].x, P[who].y}; evs[nev++] = e; }
}
static uint32_t rs = 12345;
static int rnd(int n) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return n > 0 ? (int)((rs >> 3) % (unsigned)n) : 0; }
static float frnd(void) { return rnd(10000) / 10000.0f; }
static float wrap(float a) { while (a > PI2 / 2) a -= PI2; while (a < -PI2 / 2) a += PI2; return a; }
static float dist(float x, float y) { return sqrtf(x * x + y * y); }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }
static int at(const uint8_t *g, float x, float y) {
    int ix = (int)x, iy = (int)y; if (x < 0 || y < 0 || ix >= S || iy >= S) return OUT; return g[ix * S + iy];
}
static void grow(Box *b, int x, int y, int r) {
    b->x0 = imax(0, imin(b->x0, x - r)); b->y0 = imax(0, imin(b->y0, y - r));
    b->x1 = imin(S - 1, imax(b->x1, x + r)); b->y1 = imin(S - 1, imax(b->y1, y + r));
}
static const Box NOBOX = {S, S, -1, -1};

static inline void give(int k, int o) {
    int b = own[k]; if (b == OUT || b == o) return;
    if (b && b <= MAXP) P[b - 1].cells--;
    if (o && o <= MAXP) P[o - 1].cells++;
    own[k] = (uint8_t)o;
}
static void clear_trail(int i) {
    Player *p = &P[i];
    for (int x = p->tb.x0; x <= p->tb.x1; x++) for (int y = p->tb.y0; y <= p->tb.y1; y++) if (trl[x * S + y] == i + 1) trl[x * S + y] = 0;
    p->n = 0; p->tb = NOBOX;
}
static void clear_ghost(int i) {
    Player *p = &P[i];
    for (int x = p->lb.x0; x <= p->lb.x1; x++) for (int y = p->lb.y0; y <= p->lb.y1; y++) if (own[x * S + y] == GHOST + i) own[x * S + y] = 0;
    p->lb = NOBOX;
}
static void kill_player(int i, int by, int why) {
    Player *p = &P[i]; if (!p->alive) return;
    ev(EV_DEATH, i, by, why, p->cells);
    if (by >= 0 && by != i) P[by].kills++;
    p->alive = 0; p->hunt = -1; p->respawn = 150 + rnd(200); p->ghost = 40;
    clear_trail(i);
    for (int x = p->lb.x0; x <= p->lb.x1; x++) for (int y = p->lb.y0; y <= p->lb.y1; y++) if (own[x * S + y] == i + 1) own[x * S + y] = (uint8_t)(GHOST + i);
    p->cells = 0;
}
static int spawn(int i) {
    Player *p = &P[i]; clear_ghost(i);
    for (int t = 0; t < (conquest ? 4000 : 300); t++) {
        float a = frnd() * PI2, d = sqrtf(frnd()) * (RAD - BASE - 8), x = MID + cosf(a) * d, y = MID + sinf(a) * d; int ok = 1;
        if (conquest) { x = 26 + frnd() * (S - 52); y = 26 + frnd() * (S - 52); if (at(own, x, y)) continue; }
        float room = t < (conquest ? 2000 : 150) ? BASE + 26 : BASE + 2;
        for (int k = 0; k < 24 && ok; k++) for (float r = 0; r <= room; r += 6) {
            float qx = x + cosf(k * PI2 / 24) * r, qy = y + sinf(k * PI2 / 24) * r; int o = at(own, qx, qy);
            if (conquest && o == OUT && r <= BASE) { ok = 0; break; }
            if ((o && o <= MAXP) || (at(trl, qx, qy) && o != OUT)) { ok = 0; break; }
        }
        for (int k = 0; k < nplayers && ok; k++) if (k != i && P[k].alive && dist(P[k].x - x, P[k].y - y) < room + 25) ok = 0;
        if (!ok) continue;
        p->x = x; p->y = y; p->a = p->want = atan2f(MID - y, MID - x) + frnd() - 0.5f;
        p->alive = 1; p->wait = 45; p->n = 0; p->kills = p->cells = 0; p->ticks = 0; p->homed = 0; p->leg = 0; p->hunt = -1; p->think = i;
        p->lb = p->tb = NOBOX; p->daring = frnd(); p->aggro = frnd(); p->exita = p->a;
        for (int u = -BASE; u <= BASE; u++) for (int v = -BASE; v <= BASE; v++) if (u * u + v * v <= BASE * BASE + 8) give(((int)x + u) * S + (int)y + v, i + 1);
        grow(&p->lb, (int)x, (int)y, BASE + 1); p->peak = p->cells;
        return 1;
    }
    return 0;
}

// ---- closing a loop: everything that can't reach the outside becomes yours ----
static int stk[60000];
static void capture(int i) {
    Player *p = &P[i]; int me = i + 1, before = p->cells, had[MAXP];
    for (int k = 0; k < nplayers; k++) had[k] = P[k].alive ? P[k].cells : 0;
    for (int x = p->tb.x0; x <= p->tb.x1; x++) for (int y = p->tb.y0; y <= p->tb.y1; y++) {
        int k = x * S + y; if (trl[k] == me) { trl[k] = 0; give(k, me); }
    }
    if (p->tb.x1 >= 0) { grow(&p->lb, p->tb.x0, p->tb.y0, 0); grow(&p->lb, p->tb.x1, p->tb.y1, 0); }
    p->n = 0; p->tb = NOBOX;
    int x0 = imax(0, p->lb.x0 - 1), x1 = imin(S - 1, p->lb.x1 + 1), y0 = imax(0, p->lb.y0 - 1), y1 = imin(S - 1, p->lb.y1 + 1), sp = 0, bad = 0;
    for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) mask[x * S + y] = own[x * S + y] == me;
    #define PUSH(k) do { if (sp < 59999) stk[sp++] = (k); else bad = 1; } while (0)
    for (int x = x0; x <= x1; x++) { PUSH(x * S + y0); PUSH(x * S + y1); }
    for (int y = y0; y <= y1; y++) { PUSH(x0 * S + y); PUSH(x1 * S + y); }
    while (sp) {
        int k = stk[--sp]; if (mask[k]) continue;
        int x = k / S, lo = k % S, hi = lo; uint8_t *m = mask + x * S;
        while (lo > y0 && !m[lo - 1]) lo--;
        while (hi < y1 && !m[hi + 1]) hi++;
        memset(m + lo, 1, (size_t)(hi - lo + 1));
        for (int s = -1; s <= 1; s += 2) {
            if (x + s < x0 || x + s > x1) continue;
            uint8_t *q = mask + (x + s) * S; int in = 0;
            for (int y = lo; y <= hi; y++) { if (!q[y]) { if (!in) PUSH((x + s) * S + y); in = 1; } else in = 0; }
        }
    }
    if (!bad) for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) if (!mask[x * S + y]) { int k = x * S + y, b = own[k]; if (conquest && i && b > 1 && b <= MAXP) continue; give(k, me); }     // defenders leave each other's land alone
    if (p->cells > p->peak) p->peak = p->cells;
    ev(EV_CAPTURE, i, -1, 0, p->cells - before);
    for (int k = 0; k < nplayers; k++) if (k != i && P[k].alive && had[k] > 0 && P[k].cells == 0 && !(conquest && i && k)) kill_player(k, i, WHY_LAND);
}

// ---- bots ----
// look along a line for our own old trail. Returns how far it is clear
static float clear_dist(int i, float a, float maxd) {
    Player *p = &P[i]; float dx = cosf(a), dy = sinf(a);
    for (float d = 9; d < maxd; d += 3) if (at(trl, p->x + dx * d, p->y + dy * d) == i + 1) return d;
    return maxd;
}
static float find_home(int i, float *ang) {
    Player *p = &P[i]; float best = 999, off = frnd() * 0.2f; if (ang) *ang = p->a;
    for (int k = 0; k < 32; k++) {
        float a = off + k * PI2 / 32, dx = cosf(a), dy = sinf(a);
        for (float d = 4; d < best && d < 420; d += 4) {
            float x = p->x + dx * d, y = p->y + dy * d; int o = at(own, x, y);
            if (o == OUT) break;
            if (d > 9 && at(trl, x, y) == i + 1) break;
            if (o == i + 1) { best = d; if (ang) *ang = a; break; }
        }
    }
    return best;
}
// no straight line home (we are around a corner): walk a coarse 96x96 grid instead
static float path_home(int i, float *ang) {
    enum { G = 96, C = S / G }; static uint16_t q[G * G]; static int16_t from[G * G]; Player *p = &P[i]; int h = 0, t = 0;
    memset(from, 0xFF, sizeof from); int s = (int)(p->x / C) * G + (int)(p->y / C); q[t++] = (uint16_t)s; from[s] = (int16_t)s;
    static const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1}, DY[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (h < t) {
        int v = q[h++], x = v / G, y = v % G; float wx = x * C + C / 2, wy = y * C + C / 2;
        if (v != s && at(own, wx, wy) == i + 1) {
            int n = 0, w = v; for (int u = v; u != s; u = from[u]) n++;
            for (int k = n; k > 3; k--) w = from[w];
            if (ang) *ang = atan2f((w % G) * C + C / 2 - p->y, (w / G) * C + C / 2 - p->x); return n * (float)C;
        }
        for (int e = 0; e < 8; e++) {
            int nx = x + DX[e], ny = y + DY[e], u = nx * G + ny; if (nx < 0 || ny < 0 || nx >= G || ny >= G || from[u] >= 0) continue;
            float ux = nx * C + C / 2, uy = ny * C + C / 2; int o = at(own, ux, uy); if (o == OUT) continue;
            if (at(trl, ux, uy) == i + 1 && dist(ux - p->x, uy - p->y) > 12) continue;
            from[u] = (int16_t)v; q[t++] = (uint16_t)u;
        }
    }
    return 999;
}
static float danger(int i) {
    Player *p = &P[i]; float best = 1e9f;
    for (int k = 0; k < nplayers; k++) {
        Player *e = &P[k]; if (k == i || !e->alive || e->wait || (conquest && i && k)) continue;
        float d = dist(e->x - p->x, e->y - p->y); d *= d; if (d < best) best = d;
        if (e->x < p->tb.x0 - 150 || e->x > p->tb.x1 + 150 || e->y < p->tb.y0 - 150 || e->y > p->tb.y1 + 150) continue;
        for (int j = 0; j < p->n; j += 5) { float u = e->x - p->tx[j], v = e->y - p->ty[j]; d = u * u + v * v; if (d < best) best = d; }
    }
    return sqrtf(best);
}
static int may_hunt(int i) {
    if (!conquest || !i) return 1; int n = 0; for (int k = 1; k < nplayers; k++) if (k != i && P[k].alive && P[k].hunt == 0) n++;
    return n < hunters;
}
static void bot_think(int i) {
    int lv = conquest && !i ? 2 : level;       // (only the test ever lets a bot drive you)
    Player *p = &P[i]; int me = i + 1, home = at(own, p->x, p->y) == me;
    static const float margin[3] = {-25, 6, 16}, sight[3] = {45, 80, 120}; static const int goof[3] = {15, 6, 2}, newbie[3] = {1200, 600, 240};   // leave new players alone for a bit
    float ha = p->a, hd = home ? 0 : find_home(i, &ha); if (hd > 900) hd = path_home(i, &ha);
    float dng = home ? 999 : danger(i);
    p->homed = hd;
    int run = !home && dng < hd * 1.15f + margin[lv] + (1 - p->daring) * 10;
    if (run && rnd(100) < goof[lv]) run = 0;
    float want = p->a; int set = 0;

    // somebody's trail in reach?
    if (!run && may_hunt(i)) {
        float bd = 1e9f; int bk = -1, bj = 0;
        for (int k = 0; k < nplayers; k++) {
            Player *e = &P[k]; if (k == i || !e->alive || e->n < 6 || (conquest && i && k) || e->ticks < newbie[lv]) continue;
            if (p->hunt != k && p->aggro + lv * 0.2f < 0.45f) continue;
            for (int j = 0; j < e->n - 3; j += 4) { float u = e->tx[j] - p->x, v = e->ty[j] - p->y, d = u * u + v * v; if (d < bd) { bd = d; bk = k; bj = j; } }
        }
        bd = sqrtf(bd);
        if (bk >= 0 && bd < sight[lv] && bd < P[bk].homed * 1.1f + 6 && (home || hd < 170) && (bd < dng || bd < 14)) {
            want = atan2f(P[bk].ty[bj] - p->y, P[bk].tx[bj] - p->x); set = 1; p->hunt = bk; p->leg = 3;
        } else p->hunt = -1;
    } else p->hunt = -1;
    if (!set && home) {
        // head out through our own land, then plan a loop once we get outside
        if (p->leg != 0) { p->leg = 0; p->exita = p->a + (frnd() - 0.5f) * 3.6f; }
        float ex = p->x + cosf(p->exita) * 30, ey = p->y + sinf(p->exita) * 30;
        if (at(own, ex, ey) == OUT) p->exita = conquest ? p->exita + 0.7f + frnd() * 4 : atan2f(MID - p->y, MID - p->x) + (frnd() - 0.5f) * 2;
        want = p->exita + sinf(p->ticks * 0.03f) * 0.3f; set = 1;
    } else if (!set) {
        if (p->leg == 0) {
            float big = 22 + p->daring * 50 + sqrtf((float)p->cells) * 0.16f, l1 = big * (0.5f + frnd() * 0.7f), l2 = big * (0.6f + frnd());
            float s = 0; for (float d = 10; d < 60; d += 10) for (int q = -1; q <= 1; q += 2) {     // turn to the side with more to take
                int o = at(own, p->x + cosf(p->a + q * 1.2f) * d, p->y + sinf(p->a + q * 1.2f) * d); if (o != me && o != OUT) s += q; }
            p->side = s + (frnd() - 0.5f) * 5 >= 0 ? 1 : -1;
            float b = p->a + p->side * (1.3f + frnd() * 0.5f);
            p->wx[0] = p->x + cosf(p->a) * l1; p->wy[0] = p->y + sinf(p->a) * l1;
            p->wx[1] = p->wx[0] + cosf(b) * l2; p->wy[1] = p->wy[0] + sinf(b) * l2;
            for (int k = 0; k < 2; k++) { float r = dist(p->wx[k] - MID, p->wy[k] - MID); if (r > RAD - 6) { p->wx[k] = MID + (p->wx[k] - MID) * (RAD - 6) / r; p->wy[k] = MID + (p->wy[k] - MID) * (RAD - 6) / r; } }
            if (conquest) for (int k = 0; k < 2; k++) {      // keep the plan inside the border
                float x = k ? p->wx[0] : p->x, y = k ? p->wy[0] : p->y, u = p->wx[k] - x, v = p->wy[k] - y, l = dist(u, v) + 0.01f, d = 0;
                while (d < l && at(own, x + u / l * (d + 7), y + v / l * (d + 7)) != OUT) d += 4;
                if (d < l) { p->wx[k] = x + u / l * d; p->wy[k] = y + v / l * d; }
            }
            p->leg = 1;
        }
        if (run || hd > 200 || p->n > 600) p->leg = 3;
        while (p->leg < 3) {
            int k = p->leg - 1; float u = p->wx[k] - p->x, v = p->wy[k] - p->y;
            if (dist(u, v) < 10) { p->leg++; continue; }
            want = atan2f(v, u); break;
        }
        if (p->leg >= 3) want = ha;
    }
    // don't drive into our own trail
    if (!home && p->n > 8) {
        float need = 26, best = -1, bw = want;
        for (int k = 0; k < 13; k++) {
            float o = ((k + 1) / 2) * 0.42f * (k & 1 ? 1 : -1), c = clear_dist(i, want + o, need);
            if (c > best + 1) { best = c; bw = want + o; if (c >= need) break; }
        }
        want = bw;
    }
    p->want = want;
}

static void stamp(int i) {
    Player *p = &P[i]; int cx = (int)p->x, cy = (int)p->y; float r2 = (TR + 0.35f) * (TR + 0.35f);
    for (int x = imax(0, cx - TR - 1); x <= imin(S - 1, cx + TR + 1); x++) for (int y = imax(0, cy - TR - 1); y <= imin(S - 1, cy + TR + 1); y++) {
        float u = x + 0.5f - p->x, v = y + 0.5f - p->y; int k = x * S + y;
        if (u * u + v * v <= r2 && !trl[k] && own[k] != OUT) trl[k] = (uint8_t)(i + 1);
    }
    grow(&p->tb, cx, cy, TR + 1);
}
static int wall(float x, float y) {
    static const float U[8] = {3, 2.1f, 0, -2.1f, -3, -2.1f, 0, 2.1f}, V[8] = {0, 2.1f, 3, 2.1f, 0, -2.1f, -3, -2.1f};
    if (at(own, x, y) == OUT) return 1; for (int k = 0; k < 8; k++) if (at(own, x + U[k], y + V[k]) == OUT) return 1; return 0;
}
static void walk(int i) {       // move, sliding along a country's border
    Player *p = &P[i];
    for (int k = 0; k < 15; k++) {
        float a = p->a + ((k + 1) / 2) * 0.24f * (k & 1 ? 1 : -1), x = p->x + cosf(a) * SPEED, y = p->y + sinf(a) * SPEED;
        if (!wall(x, y)) { p->x = x; p->y = y; if ((i || autopilot) && k > 2) p->a = wrap(a); return; }
    }
    if (i || autopilot) p->a = wrap(p->a + 0.5f);        // cornered: turn around
}
static void world_tick(void) {
    nev = 0;
    for (int i = 0; i < nplayers; i++) {
        Player *p = &P[i];
        if (!p->alive) {
            if (p->ghost > 0 && --p->ghost == 0) clear_ghost(i);
            if ((i || autopilot) && !conquest && --p->respawn <= 0 && !spawn(i)) p->respawn = 60;
            continue;
        }
        p->ticks++;
        if (p->wait > 0) { p->wait--; if (!i && !autopilot) p->a = p->want; continue; }
        if (--p->think <= 0) { p->think = 6; if (i || autopilot) bot_think(i); else p->homed = at(own, p->x, p->y) == 1 ? 0 : find_home(i, NULL); }
        float t = wrap(p->want - p->a); if (t > TURN) t = TURN; if (t < -TURN) t = -TURN; p->a = wrap(p->a + t);
        if (conquest) walk(i); else { p->x += cosf(p->a) * SPEED; p->y += sinf(p->a) * SPEED; }
        float r = dist(p->x - MID, p->y - MID);               // slide along the edge of the map
        if (!conquest && r > RAD - TR) { p->x = MID + (p->x - MID) * (RAD - TR) / r; p->y = MID + (p->y - MID) * (RAD - TR) / r; }
        int o = at(trl, p->x + cosf(p->a) * 2.5f, p->y + sinf(p->a) * 2.5f), o2 = at(trl, p->x, p->y);
        if (o && o != OUT && o != i + 1 && !(conquest && i && o > 1)) kill_player(o - 1, i, WHY_CUT);
        if (o2 && o2 != OUT && o2 != i + 1 && !(conquest && i && o2 > 1)) kill_player(o2 - 1, i, WHY_CUT);
        if (at(own, p->x, p->y) == i + 1) { if (p->n) capture(i); }
        else {
            for (int j = 0; j < p->n - 9; j++) { float u = p->tx[j] - p->x, v = p->ty[j] - p->y; if (u * u + v * v < 9) { kill_player(i, -1, WHY_SELF); break; } }
            if (!p->alive) continue;
            stamp(i);
            if (p->n < MAXPT && (!p->n || dist(p->tx[p->n - 1] - p->x, p->ty[p->n - 1] - p->y) >= 1.5f)) { p->tx[p->n] = p->x; p->ty[p->n++] = p->y; }
        }
    }
    // bumping into each other: whoever is on their own land wins, otherwise both are out
    for (int a = 0; a < nplayers; a++) for (int b = a + 1; b < nplayers; b++) {
        Player *x = &P[a], *y = &P[b]; if (!x->alive || !y->alive || (conquest && a) || dist(x->x - y->x, x->y - y->y) > 6) continue;
        int ax = at(own, x->x, x->y) == a + 1, by = at(own, y->x, y->y) == b + 1;
        if (ax && !by) kill_player(b, a, WHY_CRASH);
        else if (by && !ax) kill_player(a, b, WHY_CRASH);
        else if (!ax && !by) { kill_player(a, b, WHY_CRASH); kill_player(b, a, WHY_CRASH); }
    }
}
// 1 to 3 shields: more defenders, smarter, and more land to claim
static const int GOALS[4] = {0, 35, 40, 45};
static int goal_cells(int c) { return total / 100 * GOALS[ctry[c].tier]; }
static int defenders(int c) { static const int D[4] = {0, 3, 4, 5}; return imin(D[ctry[c].tier], imax(3, (int)ctry[c].area / 25000)); }
static void world_reset(int country);
static void invade(int c) { static const int H[4] = {0, 1, 1, 1}, L[4] = {0, 0, 1, 1}; int t = ctry[c].tier; nplayers = 1 + defenders(c); level = L[t]; hunters = H[t]; world_reset(c); }
static void world_reset(int country) {       // -1 = the round map
    conquest = country >= 0; memset(trl, 0, sizeof trl);
    if (conquest) arena(country); else { total = 0; for (int x = 0; x < S; x++) for (int y = 0; y < S; y++) {
        float u = x + 0.5f - MID, v = y + 0.5f - MID; int in = u * u + v * v <= RAD * RAD; own[x * S + y] = in ? 0 : OUT; total += in;
    } }
    for (int i = 0; i < MAXP; i++) { P[i].alive = P[i].n = P[i].cells = P[i].ghost = 0; P[i].lb = P[i].tb = NOBOX; }
    for (int i = 0; i < nplayers; i++) spawn(i);
    nev = 0;
}
#endif
