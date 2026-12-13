/* Only open pre-rendered game graphics from an optional second directory.
 * Leave the original card, game code, and all model / book / save data alone.
 * SPDX-License-Identifier: MIT */
#include "audit_gate.h"
#undef fopen
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <strings.h>
#endif

enum { CAP = 1024 };
static char card[CAP], stage[CAP], actors[CAP];
#ifdef _WIN32
#define PATH_EQUAL(a,b,n) (_strnicmp((a),(b),(n)) == 0)
#else
#define PATH_EQUAL(a,b,n) (strncmp((a),(b),(n)) == 0)
#endif

static int absolute(char *dst, const char *src)
{
    if (!src || !*src || strlen(src) >= CAP) return 0;
    size_t n = 0;
    for (; src[n]; ++n) dst[n] = src[n]=='\\' ? '/' : src[n];
    dst[n] = '\0';
    while (n && dst[n-1]=='/') dst[--n] = '\0';
#ifdef _WIN32
    if (n < 4 || dst[1] != ':' || dst[2] != '/' || strchr(dst+2, ':')) return 0;
#else
    if (n < 2 || dst[0]!='/') return 0;
#endif
    return !strstr(dst,"//") && !strstr(dst,"/./") && !strstr(dst,"/../") &&
        strcmp(dst+n-2,"/.") && (n<3 || strcmp(dst+n-3,"/.."));
}

static int inside(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    return n && PATH_EQUAL(path,dir,n) && (path[n]=='/' || !path[n]);
}

int lw_art_prepare(int argc, char **argv)
{
    char out[CAP];
    struct stat info;
    const char *overlay = getenv("LW_ART_STAGE");
    const char *bank = getenv("LW_ART_ACTORS");
    if (argc < 4 || (strcmp(argv[1],"--life-check") && strcmp(argv[1],"--life-run")) ||
        !absolute(card,argv[2]) || !absolute(out,argv[3]) || inside(out,card) ||
        stat(out,&info)==0 || errno!=ENOENT) return 0;
    if (overlay && *overlay) {
        if (!absolute(stage,overlay) || inside(out,stage) || inside(stage,card) ||
            inside(card,stage) || stat(stage,&info)!=0) return 0;
    }
    if (bank && *bank) {
        if (!absolute(actors,bank) || inside(out,actors) || inside(actors,card) ||
            inside(card,actors) || inside(actors,stage) || inside(stage,actors) ||
            stat(actors,&info)!=0) return 0;
    }
    return 1;
}

/* Keep the local actor overlay separate. It may redirect only these six entries. */
static int actor_art(const char *rel)
{
    static const char *const names[]={
        "life/actors.lwa6", "courtyard.lwfa", "lighting/cat.walk.lwn",
        "lighting/cat.left.lwn", "lighting/dog.walk.lwn", "lighting/dog.left.lwn"
    };
    for (size_t i=0; i<sizeof(names)/sizeof(names[0]); ++i)
        if (!strcmp(names[i],rel)) return 1;
    return 0;
}

static int allowed(const char *rel)
{
    static const char *const fixed[]={
        "life/actors.lwa6", "weather/wet-layout.bin", "courtyard.lwfa", "courtyard-day.lwr", "courtyard-night.lwr",
        "daily-room.lwr", "daily-room-day.lwr", "daily-room-night.lwr",
        "rooms/kitchen-day.lwrm", "rooms/kitchen-dusk.lwrm", "rooms/kitchen-night.lwrm",
        "rooms/bedroom.lwrm"
    };
    static const char *const weather[]={".lwfa",".lwr",".lwbm",".lwn",".lww",".lwy",".lwb",".lpc"};
    for (size_t i=0; i<sizeof(fixed)/sizeof(fixed[0]); ++i)
        if (!strcmp(fixed[i],rel)) return 1;
    const char *ext=strrchr(rel,'.');
    const char *slash=strchr(rel,'/');
    if (!ext || !slash || strchr(slash+1,'/')) return 0;
    if (!strncmp(rel,"lighting/",9)) return !strcmp(ext,".lwn");
    if (strncmp(rel,"weather/",8)) return 0;
    for (size_t i=0; i<sizeof(weather)/sizeof(weather[0]); ++i)
        if (!strcmp(ext,weather[i])) return 1;
    return 0;
}

FILE *lw_art_fopen(const char *path, const char *mode)
{
    char normalized[CAP], alternate[2*CAP+2];
    if (!path || !mode) {errno=EINVAL;return NULL;}
    if (!absolute(normalized,path) || !inside(normalized,card)) return fopen(path,mode);
    if (strcmp(mode,"rb") && strcmp(mode,"r")) {errno=EACCES;return NULL;}
    if ((stage[0] || actors[0]) && normalized[strlen(card)]=='/') {
        const char *relative=normalized+strlen(card)+1;
        const char *root=actors[0] && actor_art(relative) ? actors : stage;
        if (root[0] && allowed(relative)) {
            int n=snprintf(alternate,sizeof(alternate),"%s/%s",root,relative);
            if (n<=0 || (size_t)n>=sizeof(alternate)) {errno=EINVAL;return NULL;}
            FILE *f=fopen(alternate,"rb");
            if (f) {fprintf(stderr,"[art:A/B] %s\n",relative);return f;}
            if (errno!=ENOENT) return NULL;
        }
    }
    return fopen(path,mode);
}
