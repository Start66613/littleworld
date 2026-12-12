/* Checked TF storage derived from the Dec 10 role_tf_io candidate.
 * Keep the last good side until its replacement has been read back.
 * Snapshots are the commit point. The recent ring repairs an interrupted
 * archive append on the next open, without replaying a simulated action.
 * SPDX-License-Identifier: MIT */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "lw_v6_store.h"
#include "lw_v6_bank.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define LW_MKDIR(path) _mkdir(path)
#define LW_FSYNC(file) _commit(_fileno(file))
#define LW_REGULAR(mode) (((mode) & _S_IFMT) == _S_IFREG)
#define LW_DIRECTORY(mode) (((mode) & _S_IFMT) == _S_IFDIR)
#else
#include <unistd.h>
#define LW_MKDIR(path) mkdir(path,0700)
#define LW_FSYNC(file) fsync(fileno(file))
#define LW_REGULAR(mode) S_ISREG(mode)
#define LW_DIRECTORY(mode) S_ISDIR(mode)
#endif

enum { PATH_BYTES = 384 };
typedef struct {
    char magic[4];
    uint32_t format, size, key, crc, header_crc;
} envelope_t;
typedef struct {
    lw_life_event_t event;
    uint32_t crc;
} archived_event_t;

const char *lw_life_store_status(lw_store_result_t v)
{
    static const char *const status[]={"fresh","ok","recovered","io-error","corrupt","future-version","conflict"};
    return (unsigned)v < sizeof(status)/sizeof(status[0]) ? status[v] : "unknown";
}

static int info(const char *path,struct stat *st)
{
#if defined(_WIN32) || defined(ESP_PLATFORM)
    return stat(path,st);
#else
    return lstat(path,st);
#endif
}

static bool directory(const char *path)
{
    struct stat st;
    if (!info(path,&st)) return LW_DIRECTORY(st.st_mode);
    if (errno != ENOENT || (LW_MKDIR(path) && errno != EEXIST)) return false;
    return !info(path,&st) && LW_DIRECTORY(st.st_mode);
}

static bool sync_close(FILE *file, bool ok)
{
    if (ok) ok = !fflush(file) && !LW_FSYNC(file);
    return fclose(file) == 0 && ok;
}

static lw_store_result_t read_record(const char *path, const char magic[4],
                                     void *data, size_t bytes, uint32_t *key)
{
    struct stat st;
    if (info(path,&st)) return errno == ENOENT ? LW_STORE_FRESH : LW_STORE_IO;
    if (!LW_REGULAR(st.st_mode)) return LW_STORE_CONFLICT;
    FILE *f=fopen(path,"rb");
    if (!f) return LW_STORE_IO;
    envelope_t h;
    lw_store_result_t r=LW_STORE_CORRUPT;
    if (fread(&h,1,sizeof(h),f)==sizeof(h) && !memcmp(h.magic,magic,4) &&
        h.header_crc==lw_v6_crc(&h,sizeof(h)-4)) {
        if (h.format!=1 || h.size!=bytes) r=LW_STORE_FUTURE;
        else if (h.key && fread(data,1,bytes,f)==bytes && fgetc(f)==EOF &&
                 lw_v6_crc(data,bytes)==h.crc) {
            *key=h.key;
            r=LW_STORE_OK;
        }
    }
    if (ferror(f)) r=LW_STORE_IO;
    if (fclose(f)) r=LW_STORE_IO;
    return r;
}

static bool write_record(lw_life_store_t *store, const char *path, const char magic[4],
                         const void *data, size_t bytes, uint32_t key, bool immutable)
{
    char pending[PATH_BYTES+12];
    struct stat st;
    void *check=lw_v6_space_alloc(bytes);
    if (!check) return false;
    uint32_t read_key=0;
    lw_store_result_t kind=read_record(path,magic,check,bytes,&read_key);
    bool ok=false;
    if (kind==LW_STORE_OK && read_key==key) {
        ok=!memcmp(data,check,bytes);
        goto finish;
    }
    if (kind==LW_STORE_IO || kind==LW_STORE_CONFLICT || kind==LW_STORE_FUTURE ||
        (immutable && kind!=LW_STORE_FRESH) || (kind==LW_STORE_OK && read_key>=key))
        goto finish;
    snprintf(pending,sizeof(pending),"%s.pending",path);
    if (!info(pending,&st)) {
        if (!LW_REGULAR(st.st_mode)) goto finish;
    } else if (errno!=ENOENT) goto finish;
    FILE *f=fopen(pending,"wb");
    if (!f) goto finish;
    envelope_t h={{0},1,(uint32_t)bytes,key,lw_v6_crc(data,bytes),0};
    memcpy(h.magic,magic,4);
    h.header_crc=lw_v6_crc(&h,sizeof(h)-4);
    ok=fwrite(&h,1,sizeof(h),f)==sizeof(h) && fwrite(data,1,bytes,f)==bytes;
    ok=sync_close(f,ok) && read_record(pending,magic,check,bytes,&read_key)==LW_STORE_OK &&
       read_key==key && !memcmp(data,check,bytes);
    if (!ok) goto finish;
    /* FAT cannot replace a file by rename. Only the verified inactive slot
     * can be removed. A permanent diary is never replaced. */
    if (!immutable && kind!=LW_STORE_FRESH && remove(path)) {ok=false; goto finish;}
    if (rename(pending,path)) {ok=false; goto finish;}
    ok=read_record(path,magic,check,bytes,&read_key)==LW_STORE_OK &&
       read_key==key && !memcmp(data,check,bytes);
    if (ok) store->bytes_written+=(uint32_t)(sizeof(h)+bytes);
finish:
    free(check);
    return ok;
}

static bool diary_path(const lw_life_store_t *s, unsigned actor, uint32_t day, char *out)
{
    if (actor>1 || !lw_life_valid_day(day)) return false;
    int n=snprintf(out,PATH_BYTES,"%s/%c-%08lu.lwd",s->path,'a'+actor,(unsigned long)day);
    return n>0 && n<PATH_BYTES;
}

bool lw_life_store_diary(const lw_life_store_t *s, unsigned actor, uint32_t day, lw_life_diary_t *out)
{
    char path[PATH_BYTES];
    uint32_t key=0;
    return s && out && diary_path(s,actor,day,path) &&
        read_record(path,"L6D1",out,sizeof(*out),&key)==LW_STORE_OK &&
        key==day && out->day==day && out->actor==actor && out->count<=LW_LIFE_DAILY &&
        out->bytes<sizeof(out->text) && !out->text[out->bytes];
}

static bool event_path(const lw_life_store_t *s, uint32_t id, char *out)
{
    int n=snprintf(out,PATH_BYTES,"%s/events-%08lx.lwe",s->path,(unsigned long)((id-1u)/512u));
    return n>0 && n<PATH_BYTES;
}

static unsigned long event_offset(uint32_t id)
{
    return (unsigned long)(((id-1u)%512u)*sizeof(archived_event_t));
}

bool lw_life_store_event(const lw_life_store_t *s, uint32_t id, lw_life_event_t *out)
{
    char path[PATH_BYTES];
    if (!s || !id || !out || !event_path(s,id,path)) return false;
    FILE *f=fopen(path,"rb");
    if (!f) return false;
    archived_event_t record={0};
    bool ok=!fseek(f,(long)event_offset(id),SEEK_SET) && fread(&record,1,sizeof(record),f)==sizeof(record)
            && record.event.id==id && record.crc==lw_v6_crc(&record.event,sizeof(record.event));
    if (fclose(f) || !ok) return false;
    *out=record.event;
    return true;
}

static bool archive_event(lw_life_store_t *s,const lw_life_event_t *e)
{
    char path[PATH_BYTES];
    if (!event_path(s,e->id,path)) return false;
    struct stat st;
    const bool exists=info(path,&st)==0;
    if (exists && !LW_REGULAR(st.st_mode)) return false;
    if (!exists && errno!=ENOENT) return false;
    unsigned long offset=event_offset(e->id);
    const unsigned long have=exists?(unsigned long)st.st_size:0;
    if (have<offset) return false;
    archived_event_t rec;
    memcpy(&rec.event,e,sizeof(*e));
    rec.crc=lw_v6_crc(e,sizeof(*e));
    if (have>=offset+sizeof(rec)) {
        lw_life_event_t old;
        return lw_life_store_event(s,e->id,&old) && !memcmp(&old,e,sizeof(old));
    }
    FILE *f=fopen(path,exists?"r+b":"wb");
    if (!f) return false;
    bool ok=!fseek(f,(long)offset,SEEK_SET);
    if (ok && have>offset) {
        /* Complete only a matching prefix left by a torn append. */
        uint8_t prefix[sizeof(rec)];
        ok=fread(prefix,1,have-offset,f)==have-offset && !memcmp(prefix,&rec,have-offset) &&
            !fseek(f,(long)have,SEEK_SET);
    }
    size_t remaining=sizeof(rec)-(have-offset);
    ok=ok && fwrite((const uint8_t *)&rec+(have-offset),1,remaining,f)==remaining;
    if (!sync_close(f,ok)) return false;
    s->bytes_written+=(uint32_t)remaining;
    return true;
}

static bool flush_archive(lw_life_store_t *s,const lw_life_state_t *state)
{
    if (s->archived>state->sequence || state->sequence-s->archived>LW_LIFE_HOT) return false;
    while (s->archived<state->sequence) {
        const lw_life_event_t *e=lw_life_event(state,s->archived+1u);
        if (!e || !archive_event(s,e)) return false;
        ++s->archived;
    }
    for (unsigned a=0; a<2; ++a) {
        const lw_life_diary_t *d=&state->people[a].diary;
        if (!d->day || !d->count || d->day==s->diary_day[a]) continue;
        char path[PATH_BYTES];
        if (!diary_path(s,a,d->day,path) || !write_record(s,path,"L6D1",d,sizeof(*d),d->day,true))
            return false;
        s->diary_day[a]=d->day;
    }
    return true;
}

lw_store_result_t lw_life_store_open(lw_life_store_t *s, const char *root, lw_life_state_t *state,
                                     uint32_t seed)
{
    if (!s || !state) return LW_STORE_IO;
    memset(s,0,sizeof(*s));
    s->status=LW_STORE_IO;
    lw_life_init_state(state,seed);
    if (!root || !*root || strlen(root)+12u >= sizeof(s->path)) return s->status;
    snprintf(s->path,sizeof(s->path),"%s/life",root);
    if (!directory(s->path)) return s->status;
    memcpy(s->path+strlen(s->path),"/save",6);
    if (!directory(s->path)) return s->status;
    lw_life_state_t *other=lw_v6_space_alloc(sizeof(*other));
    if (!other) return s->status;
    bool damaged=false;
    for (unsigned slot=0; slot<2; ++slot) {
        char path[PATH_BYTES];
        snprintf(path,sizeof(path),"%s/world.%c",s->path,'a'+slot);
        uint32_t key=0;
        lw_store_result_t r=read_record(path,"L6S1",other,sizeof(*other),&key);
        if (r==LW_STORE_FRESH) continue;
        if (r==LW_STORE_IO || r==LW_STORE_FUTURE || r==LW_STORE_CONFLICT) {
            free(other); return s->status=r;
        }
        if (r!=LW_STORE_OK || !lw_life_valid_state(other) || other->generation!=key) {
            damaged=true; continue;
        }
        if (s->generation==key && memcmp(state,other,sizeof(*other))) {
            free(other); return s->status=LW_STORE_CONFLICT;
        }
        if (key>s->generation) {
            memcpy(state,other,sizeof(*other));
            s->slot=(uint8_t)slot;
            s->generation=key;
        }
    }
    free(other);
    if (!s->generation && damaged) return s->status=LW_STORE_CORRUPT;
    s->sequence=state->sequence;
    s->archived=s->sequence>LW_LIFE_HOT?s->sequence-LW_LIFE_HOT:0;
    if (!flush_archive(s,state)) return s->status=LW_STORE_CONFLICT;
    /* Do not reuse IDs from a corrupted newer checkpoint. Preserve valid
     * archived facts, but do not project unverified changes onto the actors. */
    lw_life_event_t tail;
    unsigned extra=0;
    while (extra<LW_LIFE_HOT && lw_life_store_event(s,state->sequence+1,&tail)) {
        if (!s->generation || !damaged || tail.actor>1 || tail.day>state->day)
            return s->status=LW_STORE_CONFLICT;
        state->recent[state->sequence%LW_LIFE_HOT]=tail;
        ++state->sequence; ++extra;
    }
    if (extra && (!lw_life_valid_state(state) || lw_life_store_event(s,state->sequence+1,&tail)))
        return s->status=LW_STORE_CONFLICT;
    s->archived=s->sequence=state->sequence;
    s->writable=true;
    return s->status=damaged?LW_STORE_RECOVERED:s->generation?LW_STORE_OK:LW_STORE_FRESH;
}

bool lw_life_store_save(lw_life_store_t *s, const lw_life_state_t *state)
{
    if (!s || !state || !s->writable) return false;
    if (s->generation>=UINT32_MAX-1 || !lw_life_valid_state(state) || state->sequence<s->sequence ||
        state->sequence-s->archived>LW_LIFE_HOT) {
        ++s->errors; s->status=LW_STORE_CONFLICT; return false;
    }
    lw_life_state_t *copy=lw_v6_space_alloc(sizeof(*copy));
    if (!copy) {++s->errors; s->status=LW_STORE_IO; return false;}
    memcpy(copy,state,sizeof(*copy));
    copy->generation=s->generation+1;
    const unsigned dest=s->generation?s->slot^1u:0;
    char path[PATH_BYTES];
    snprintf(path,sizeof(path),"%s/world.%c",s->path,'a'+dest);
    bool ok=write_record(s,path,"L6S1",copy,sizeof(*copy),copy->generation,false);
    if (ok) {
        s->generation=copy->generation; s->slot=(uint8_t)dest;
        s->sequence=copy->sequence;
        ++s->commits;
        ok=flush_archive(s,copy);
    }
    free(copy);
    if (!ok) ++s->errors;
    s->status=ok?LW_STORE_OK:LW_STORE_IO;
    return ok;
}
