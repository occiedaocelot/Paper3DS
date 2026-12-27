// Paper 3DS - 3DS entry point (screens, buttons, sound, keyboard, saving)
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <malloc.h>
#include "game.h"
#include "dl.h"
// made by the build from the files in data/. Delete title.bin or music.bin and the game uses its own plain title or tune
#if __has_include("title_bin.h")
#include "title_bin.h"
#define HAVE_TITLE
#endif
#if __has_include("world_bin.h")
#include "world_bin.h"
#define HAVE_WORLD
#endif
#if __has_include("ads_bin.h")
#include "ads_bin.h"
#include "roots_bin.h"
#define HAVE_ADS
#endif
#if __has_include("music_bin.h")
#include "music_bin.h"
#define HAVE_MUSIC
#endif

#define ABUF 4
#define AFRAMES 1024
#define DIR "sdmc:/3ds/Paper3DS"
#define SAVEPATH DIR "/save.dat"
static ndspWaveBuf wb[ABUF];
static s16 *abuf[ABUF];

int plat_keyboard(char *buf, int max, const char *hint) {
    SwkbdState kb; char tmp[64];
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, max - 1);
    swkbdSetHintText(&kb, hint);
    swkbdSetInitialText(&kb, buf);
    swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    if (swkbdInputText(&kb, tmp, sizeof tmp) != SWKBD_BUTTON_CONFIRM) return 0;
    int o = 0;      // the game font only has plain characters
    for (int i = 0; tmp[i] && o < max - 1; i++) if ((unsigned char)tmp[i] >= 32 && (unsigned char)tmp[i] < 127) buf[o++] = tmp[i];
    buf[o] = 0;
    return o > 0;
}
// ---------- Games tab: download on a second thread, install as it arrives ----------
static Handle cia; static Thread dlt; static const char *dlurl; static u64 dltitle; static int am, net, locked;
static void am_on(void) { if (!am) am = R_SUCCEEDED(amInit()); }
int plat_installed(uint64_t title) { am_on(); u64 t = title; AM_TitleInfo e; return am && R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, 1, &t, &e)); }
int plat_random(unsigned char *o, unsigned n) { return R_SUCCEEDED(sslcGenerateRandomData(o, n)); }
int sink_open(int size) {
    FS_ArchiveResource r; if (R_SUCCEEDED(FSUSER_GetSdmcArchiveResource(&r)) && (u64)r.freeClusters * r.clusterSize < (u64)size + (8 << 20)) { snprintf(dl_err, sizeof dl_err, "Not enough room on the SD card"); return 0; }
    return am && R_SUCCEEDED(AM_StartCiaInstall(MEDIATYPE_SD, &cia));
}
int sink_write(const void *d, int n, int off) { u32 w = 0; return R_SUCCEEDED(FSFILE_Write(cia, &w, (u64)off, d, (u32)n, 0)) && w == (u32)n; }
int sink_close(int keep) { if (keep) return R_SUCCEEDED(AM_FinishCiaInstall(cia)); AM_CancelCIAInstall(cia); return 1; }
static void dl_thread(void *p) { (void)p; dl_run(dlurl, dltitle); }
static void dl_reap(void) { if (dlt) { threadJoin(dlt, U64_MAX); threadFree(dlt); dlt = NULL; } }
static void lock(int on) { if (on != locked) { locked = on; aptSetHomeAllowed(!on); aptSetSleepAllowed(!on); } }        // no HOME Menu or sleep in the middle of an install
void plat_cancel(void) { dl_stop = 1; }
void plat_launch(uint64_t title) { aptSetChainloader(title, MEDIATYPE_SD); }
void plat_download(const char *url, uint64_t title) {
    dl_reap(); dl_err[0] = 0; dl_stop = 0; dl_got = dl_size = 0; dl_state = DL_ERROR; am_on();
    if (!net) { static u32 *soc; if (!soc) soc = (u32 *)memalign(0x1000, 0x100000); net = soc && R_SUCCEEDED(socInit(soc, 0x100000)) && R_SUCCEEDED(sslcInit(0)); }
    if (!net || !am) { snprintf(dl_err, sizeof dl_err, net ? "Can't install games from here" : "No internet. Is Wi-Fi on?"); return; }
    dlurl = url; dltitle = title; dl_state = DL_CONNECT; s32 pr = 0x30; svcGetThreadPriority(&pr, CUR_THREAD_HANDLE);
    lock(1); dlt = threadCreate(dl_thread, NULL, 96 * 1024, pr + 1, -2, false);      // lower priority, so the menu stays smooth
    if (!dlt) { lock(0); snprintf(dl_err, sizeof dl_err, "Out of memory"); dl_state = DL_ERROR; }
}
static void save(void) {
    const void *d; int n; if (!game_save_blob(&d, &n)) return;
    mkdir("sdmc:/3ds", 0777); mkdir(DIR, 0777);
    FILE *f = fopen(SAVEPATH, "wb"); if (f) { fwrite(d, 1, (size_t)n, f); fclose(f); }
}
static void on_apt(APT_HookType t, void *p) {
    (void)p; if (t == APTHOOK_ONSUSPEND || t == APTHOOK_ONSLEEP) game_pause();     // HOME button or lid closed
}

int main(void) {
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    osSetSpeedupEnable(true);       // full speed on New 3DS
    static unsigned char blob[256]; int len = 0;
    FILE *f = fopen(SAVEPATH, "rb"); if (f) { len = (int)fread(blob, 1, sizeof blob, f); fclose(f); }
#ifdef HAVE_WORLD
    game_set_world(world_bin, world_bin_size);
#endif
    game_init(len ? blob : NULL, len, (unsigned)osGetTime() | 1);
#ifdef HAVE_TITLE
    game_set_title(title_bin);
#endif
#ifdef HAVE_ADS
    game_set_ads(ads_bin, ads_bin_size); dl_roots(roots_bin, roots_bin_size);
#endif
#ifdef HAVE_MUSIC
    game_set_music(music_bin, music_bin_size);
#endif
    aptHookCookie hook; aptHook(&hook, on_apt, NULL);

    int audio = R_SUCCEEDED(ndspInit());
    if (audio) {
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspChnReset(0);
        ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
        ndspChnSetRate(0, 22050.0f);
        ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
        float mix[12]; memset(mix, 0, sizeof mix); mix[0] = mix[1] = 1.0f;
        ndspChnSetMix(0, mix);
        for (int i = 0; i < ABUF; i++) {
            abuf[i] = (s16 *)linearAlloc(AFRAMES * 4);
            memset(&wb[i], 0, sizeof wb[i]);
            wb[i].data_vaddr = abuf[i]; wb[i].nsamples = AFRAMES;
            game_audio(abuf[i], AFRAMES);
            DSP_FlushDataCache(abuf[i], AFRAMES * 4);
            ndspChnWaveBufAdd(0, &wb[i]);
        }
    }
    int next = 0; u64 last = osGetTime();
    while (aptMainLoop()) {
        hidScanInput();
        GInput in; memset(&in, 0, sizeof in);
        in.held = hidKeysHeld(); in.down = hidKeysDown();
        circlePosition cp; hidCircleRead(&cp); in.cx = cp.dx; in.cy = cp.dy;
        if (in.held & KEY_TOUCH) { touchPosition tp; hidTouchRead(&tp); in.touching = 1; in.tx = tp.px; in.ty = tp.py; }
        u64 now = osGetTime(); float dt = (float)(now - last); last = now; if (dt > 100) dt = 100;
        if (game_update(&in, dt)) break;
        // refill sound buffers in the order they were queued
        if (audio) while (wb[next].status == NDSP_WBUF_DONE) {
            game_audio(abuf[next], AFRAMES); DSP_FlushDataCache(abuf[next], AFRAMES * 4); ndspChnWaveBufAdd(0, &wb[next]); next = (next + 1) % ABUF;
        }
        game_draw_top((u16 *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL));
        game_draw_bottom((u16 *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL));
        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
        save(); if (locked && dl_state >= DL_DONE) lock(0);
    }
    game_closing(); save(); dl_stop = 1; dl_reap(); lock(0);
    if (net) { sslcExit(); socExit(); } if (am) amExit();
    aptUnhook(&hook);
    if (audio) { ndspChnReset(0); for (int i = 0; i < ABUF; i++) linearFree(abuf[i]); ndspExit(); }
    gfxExit();
    return 0;
}
