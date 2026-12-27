// The games shown in the Games tab and the Home ad. To add one: copy a line, fill it in, and run tools/make_ads.py for its picture.
// title = 0x0004000000000000 + the UniqueId from that game's cia.rsf with two zeros after it.
#ifndef ADS_H
#define ADS_H
#include <stdint.h>
typedef struct { const char *repo, *name, *by, *line, *url; uint64_t title; int mb10; } Ad;      // mb10 = size in tenths of a MB
#define GH(r) "https://github.com/occiedaocelot/" r "/releases/latest/download/" r ".cia"
#define ME "CrazyCameraCatGamez"
static const Ad ADS[] = {
    {"Slither3DS",     "Slither 3DS", ME, "The real slither.io servers", GH("Slither3DS"),     0x000400000F517300ULL, 33},
    {"OcciesNextbots", "Occie's Nextbots", ME, "Run from the nextbots!",              GH("OcciesNextbots"), 0x000400000F0CC500ULL, 172},
    {"TalkingOccie",   "Talking Occie", ME, "He copies everything you say",        GH("TalkingOccie"),   0x000400000F0CCB00ULL, 27},
    {"SUROI3DSCLIENT", "Suroi 3DS Client", ME, "2D battle royale, online",            GH("SUROI3DSCLIENT"), 0x000400000F10C700ULL, 348},
    {"RoBrew", "RoBrew", "Star", "Roblox homebrew for the 3DS", "https://github.com/journalrobrew/robrewupdate/raw/main/latest/RoBrew.cia", 0x000400000F8B2700ULL, 624},
};
#define NADS ((int)(sizeof ADS / sizeof *ADS))
#endif
