// Versioned, private DOS disk pairs. SQLite owns the rollback journal and
// commits the complete generation and slot pointer in one transaction.
#include "saves.h"
#include <SDL.h>
#include <sqlite3.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/sha.h>
#endif

typedef unsigned char Byte;
typedef long long Id;
static sqlite3 *db;
static SDL_Window *window;
static int game, slot;
static Id head, parent;
static const char *profile;
static char baseline[195];

static void hash(const void *data, unsigned length, char out[65])
{
    Byte digest[32];
#ifdef __APPLE__
    CC_SHA256(data, length, digest);
#else
    SHA256(data, length, digest);
#endif
    for (unsigned i = 0; i < 32; i++) sprintf(out + 2*i, "%02x", digest[i]);
}

static int identify(const Byte *program, const Byte *a, const Byte *b, int replay)
{
    // Program, A, B. Keep in sync with docs/media/starflight{1,2}.sha256.
    static const char *known[] = {
        "ed9e0627de20b551e10422100008e7a19b2b83e6bfcb74b559e3c2f8be56c0c2:"
        "26eb04b35230d7b27fb5d5ca9d72f4d5315028a5265bac1ae2dfd34fa0070017:"
        "e49c9cf22c5484889a4e53f64367fdc902c49c0e889af2293185756dcf60c388",
        "b2a935e365d72faf24c15ba1e92bb30dd8150e373d7a1c62849ea44a0ce062cb:"
        "ea02c759b311058e332fff565eae13a698e7abecb24030c18b58a4a28d5a98ee:"
        "7274ba384c4338f96811f862637dc352165028e11fa1bcc755372cb822b3b55e"
    };
    hash(program, game == 1 ? 54183 : 54512, baseline);
    baseline[64] = ':';
    hash(a, SAVE_A, baseline + 65);
    baseline[129] = ':';
    hash(b, SAVE_B, baseline + 130);
    if (!strcmp(baseline, known[game-1])) return 1;
    // Only the isolated replay database accepts tests/replay.py's
    // preflight fixtures. Preserve their distinct B identity on disk.
    static const char *preflight[] = {
        "ecf82d6a58272bb9c097ca7c32705ef36e4fa92a351c040bf3788696f8ce7282",
        "b5c1a0612e9b150692d2291e5913b69f533ef32e5ca993677c055ae71225af20"
    };
    return replay && !memcmp(baseline,known[game-1],130) && !strcmp(baseline+130,preflight[game-1]);
}

static int valid(const Byte *a, const Byte *b)
{
    // Guest checksum covers three slices of A. SF2 does not refresh
    // B's save flag and timestamp in the same way as SF1.
    static const unsigned ranges[2][6] = {
        {62464,104440,114688,131072,133120,176784},
        {76800,118440,129024,161892,180224,244256}
    };
    if (a[4088] != 1 || !(a[4084] | a[4085])) return 0;
    if (game == 1 && (b[4088] != 1 || memcmp(a+4084,b+4084,2))) return 0;
    const unsigned *r = ranges[game-1];
    unsigned sum = 0;
    for (int i = 0; i < 6; i += 2)
        for (unsigned j = r[i]; j < r[i+1]; j++) sum += a[j];
    return (sum & 65535) == (a[4086] | a[4087] << 8);
}

int SaveArguments(SaveOptions *o, int g, int argc, char **argv)
{
    *o = (SaveOptions){.game=g, .slot=1};
    int standard = 0, selectedVideo = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--new")) o->fresh = 1;
        else if (!strcmp(arg, "--list-saves")) o->list = 1;
        else if (!strcmp(arg, "--standard-credits")) standard = 1; // Legacy spelling for the default.
        else if (!strcmp(arg, "--dev")) o->dev = 1;
        else if (!strcmp(arg, "--no-save")) o->temporary = 1;
        else if (g == 2 && !strcmp(arg, "--smoke") && argc == 2) o->smoke = 1;
        else if (i+1 == argc) goto usage;
        else if (g == 2 && !strcmp(arg, "--video")) {
            if (selectedVideo) goto usage;
            selectedVideo = 1;
            const char *mode = argv[++i];
            if (!SDL_strcasecmp(mode,"ega")) o->video = VIDEO_EGA;
            else if (!SDL_strcasecmp(mode,"cga")) o->video = VIDEO_CGA;
            else if (!SDL_strcasecmp(mode,"vga")) o->video = VIDEO_VGA;
            else goto usage;
        }
        else if (!strcmp(arg, "--save-dir")) o->directory = argv[++i];
        else if (!strcmp(arg, "--record")) o->record = argv[++i];
        else if (!strcmp(arg, "--playback")) o->playback = argv[++i];
        else if (!strcmp(arg, "--replay")) o->script = argv[++i];
        else if (!strcmp(arg, "--slot") || !strcmp(arg, "--generation")) {
            char *end;
            errno = 0;
            Id n = strtoll(argv[++i], &end, 10);
            if (*end || errno || n <= 0) goto usage;
            if (!strcmp(arg, "--slot")) {
                if (n > 99) goto usage;
                o->slot = (int)n;
            } else o->generation = n;
        } else goto usage;
    }
    if (o->smoke || (o->script && !o->directory)) o->temporary = 1;
    if ((selectedVideo && (o->list || o->playback)) ||
        (o->dev && (standard || o->list)) ||
        (o->playback && (o->record || o->slot != 1 || o->fresh || standard || o->dev ||
                         o->generation || o->temporary)) ||
        ((o->record || o->playback) && (o->script || o->list || o->smoke)) ||
        (o->fresh && o->generation) || (o->directory && !*o->directory) ||
        (o->temporary && (o->generation || o->list || o->directory || o->fresh)) ||
        (o->list && (o->script || o->fresh || o->generation))) goto usage;
    return 1;
usage:
    fprintf(stderr, "Usage: %s [--slot 1..99] [--new | --generation N | --list-saves | --no-save]"
                    " [--dev] [--save-dir DIR] [--replay FILE | --record FILE | --playback FILE]%s\n", argv[0], g == 2 ? " [--video vga|ega|cga] or --smoke" : "");
    return 0;
}

static int sql(const char *command)
{
    if (sqlite3_exec(db,command,NULL,NULL,NULL) == SQLITE_OK) return 1;
    fprintf(stderr,"Save database: %s\n",sqlite3_errmsg(db));
    return 0;
}

static sqlite3_stmt *prepare(const char *query)
{
    sqlite3_stmt *s = NULL;
    if (sqlite3_prepare_v2(db,query,-1,&s,NULL) != SQLITE_OK)
        fprintf(stderr,"Save database: %s\n",sqlite3_errmsg(db));
    return s;
}

static Id current(void)
{
    sqlite3_stmt *s = prepare("SELECT generation FROM slots WHERE slot=?");
    if (!s) return -1;
    sqlite3_bind_int(s,1,slot);
    int rc = sqlite3_step(s);
    Id id = rc == SQLITE_ROW ? sqlite3_column_int64(s,0) : rc == SQLITE_DONE ? 0 : -1;
    sqlite3_finalize(s);
    return id;
}

// Bind the hashes to a single generation, including its ancestry.
static void seal(char out[65], Id id, Id previous, const char *ha, const char *hb)
{
    char buffer[512];
    int n = snprintf(buffer,sizeof buffer,"1/%d/%d/%lld/%lld/%s/%s/%d/%s/%d/%s",
                     game,slot,id,previous,profile,baseline,SAVE_A,ha,SAVE_B,hb);
    hash(buffer,n,out);
}

static int equal(sqlite3_stmt *s, int col, const char *text)
{
    const unsigned char *p = sqlite3_column_text(s,col);
    return p && sqlite3_column_bytes(s,col) == (int)strlen(text) && !memcmp(p,text,strlen(text));
}

static int restore(Id id, Byte *a, Byte *b)
{
    sqlite3_stmt *s = prepare("SELECT parent,profile,baseline,a,b,sha_a,sha_b,seal FROM generations "
                              "WHERE slot=? AND id=? AND game=? AND version=1");
    if (!s) return 0;
    sqlite3_bind_int(s,1,slot);
    sqlite3_bind_int64(s,2,id);
    sqlite3_bind_int(s,3,game);
    int ok = sqlite3_step(s) == SQLITE_ROW && equal(s,1,profile) && equal(s,2,baseline) &&
             sqlite3_column_bytes(s,3) == SAVE_A && sqlite3_column_bytes(s,4) == SAVE_B;
    if (ok) {
        const Byte *x = sqlite3_column_blob(s,3), *y = sqlite3_column_blob(s,4);
        char ha[65], hb[65], digest[65];
        ok = x && y && valid(x,y);
        if (ok) {
            hash(x,SAVE_A,ha);
            hash(y,SAVE_B,hb);
            seal(digest,id,sqlite3_column_int64(s,0),ha,hb);
            ok = equal(s,5,ha) && equal(s,6,hb) && equal(s,7,digest);
        }
        if (ok && a) {
            memcpy(a,x,SAVE_A);
            memcpy(b,y,SAVE_B);
        }
    }
    sqlite3_finalize(s);
    return ok;
}

static void update_title(void)
{
    if (!window) return;
    char title[128];
    if (!db) snprintf(title,sizeof title,"Starflight %d - RAM only",game);
    else if (!parent) snprintf(title,sizeof title,"Starflight %d - Slot %d - New game",game,slot);
    else snprintf(title,sizeof title,"Starflight %d - Slot %d - Generation %lld",game,slot,parent);
    SDL_SetWindowTitle(window,title);
}

void SaveAttachWindow(SDL_Window *w)
{
    window = w;
    update_title();
}

long long SaveGeneration(void) { return parent; }

void SaveClose(void)
{
    window = NULL;
    if (db) sqlite3_close(db);
    db = NULL;
}

// Apply once to the mounted RAM copy. BANK stores master and working balances as high word first.
static void dev_credits(Byte *b)
{
    const unsigned amount = 9000000;
    unsigned offset = game == 1 ? 0x96fb : 0x2279a;
    for (unsigned i = offset; i < offset+8; i += 4) {
        b[i] = amount >> 16;
        b[i+1] = amount >> 24;
        b[i+2] = amount & 255;
        b[i+3] = (amount >> 8) & 255;
    }
    fprintf(stderr,"SF%d developer balance %u credits\n",game,amount);
}

int SaveMount(const SaveOptions *o, const Byte *program, Byte *a, Byte *b)
{
    game = o->game;
    slot = o->slot;
    profile = game == 1 ? "sf1-ega-384" : "sf2-vga-3090";
    if (o->temporary) {
        if (o->dev) {
            if (!identify(program,a,b,o->script != NULL)) {
                fprintf(stderr, "--dev requires verified game files.\n");
                return 0;
            }
            dev_credits(b);
        }
        fprintf(stderr,"SF%d temporary session, RAM only.\n",game);
        return 1;
    }
    if (!identify(program,a,b,o->script != NULL)) {
        fprintf(stderr,"SF%d reference trio differs from docs/media/starflight%d.sha256. "
                       "Persistent slots require the verified originals.\n",game,game);
        return 0;
    }
    if (o->playback && !o->generation) {
        if (o->dev) dev_credits(b);
        return 1;
    }
    char *pref = o->directory ? NULL : SDL_GetPrefPath("Starflight","SDL");
    const char *dir = o->directory ? o->directory : pref;
    if (!dir) { fprintf(stderr,"Save directory: %s\n",SDL_GetError()); return 0; }
    char *path = sqlite3_mprintf("%s%s%ssf%d.sqlite3",dir,dir[strlen(dir)-1]=='/' ? "" : "/",
                                 o->script ? "replay-" : "",game);
    SDL_free(pref);
    if (!path) return 0;
    fprintf(stderr,"SF%d saves %s (slot %d)\n",game,path,slot);
    // Recorded sessions can read their original generation only. Close
    // the database before the first guest instruction, including on error.
    if (o->playback) {
        int ok = sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL) == SQLITE_OK &&
                 restore(o->generation,a,b);
        sqlite3_free(path);
        SaveClose();
        if (ok && o->dev) dev_credits(b);
        if (!ok) fprintf(stderr,"Playback requires SF%d slot %d generation %lld.\n",
                         game,slot,o->generation);
        return ok;
    }
    int rc = sqlite3_open_v2(path,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,NULL);
    sqlite3_free(path);
    if (rc != SQLITE_OK) {
        fprintf(stderr,"Cannot open save directory or database: %s\n",sqlite3_errmsg(db));
        return 0;
    }
    sqlite3_busy_timeout(db,3000);
    if (!sql("PRAGMA synchronous=EXTRA; PRAGMA fullfsync=ON;"
             "CREATE TABLE IF NOT EXISTS slots(slot INTEGER PRIMARY KEY,generation INTEGER NOT NULL);"
             "CREATE TABLE IF NOT EXISTS generations("
             "slot INTEGER NOT NULL,id INTEGER NOT NULL,parent INTEGER NOT NULL,"
             "created TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,version INTEGER NOT NULL,"
             "game INTEGER NOT NULL,profile TEXT NOT NULL,baseline TEXT NOT NULL,"
             "a BLOB NOT NULL CHECK(length(a)=256000),b BLOB NOT NULL CHECK(length(b)=362496),"
             "sha_a TEXT NOT NULL,sha_b TEXT NOT NULL,seal TEXT NOT NULL,PRIMARY KEY(slot,id));")) return 0;
    if ((head = current()) < 0) return 0;
    if (o->list) {
        sqlite3_stmt *s = prepare("SELECT id,parent,created FROM generations WHERE slot=? ORDER BY id DESC");
        if (!s) return 0;
        sqlite3_bind_int(s,1,slot);
        while ((rc = sqlite3_step(s)) == SQLITE_ROW) {
            Id id = sqlite3_column_int64(s,0);
            printf("%c generation %lld  parent %lld  %s UTC  %s\n",id==head?'*':' ',id,
                   sqlite3_column_int64(s,1),sqlite3_column_text(s,2),restore(id,NULL,NULL)?"verified":"INVALID");
        }
        sqlite3_finalize(s);
        if (!head) puts("Empty slot");
        return rc == SQLITE_DONE;
    }
    parent = o->fresh ? 0 : o->generation ? o->generation : head;
    if (parent && !restore(parent,a,b)) {
        fprintf(stderr,"Cannot validate SF%d slot %d generation %lld. "
                       "Use --list-saves and --generation N to select a verified save.\n",game,slot,parent);
        return 0;
    }
    if (parent) fprintf(stderr,"Restored SF%d slot %d generation %lld\n",game,slot,parent);
    else fprintf(stderr,"New SF%d game. Prior generations remain available.\n",game);
    if (o->dev) dev_credits(b);
    return 1;
}

static int publish(const Byte *a, const Byte *b)
{
    if (!db) return 1;
    if (!valid(a,b)) {
        fprintf(stderr,"SF%d incomplete save or guest checksum mismatch\n",game);
        return 0;
    }
    char ha[65], hb[65], digest[65];
    hash(a,SAVE_A,ha);
    hash(b,SAVE_B,hb);
    if (!sql("BEGIN IMMEDIATE")) return 0;
    if (current() != head || head == INT64_MAX) {
        fprintf(stderr,"Slot changed in another session or is unavailable.\n");
        goto fail;
    }
    Id id = head + 1;
    seal(digest,id,parent,ha,hb);
    sqlite3_stmt *s = prepare("INSERT INTO generations(slot,id,parent,version,game,profile,baseline,"
                              "a,b,sha_a,sha_b,seal) VALUES(?,?,?,1,?,?,?,?,?,?,?,?)");
    if (!s) goto fail;
    sqlite3_bind_int(s,1,slot);
    sqlite3_bind_int64(s,2,id);
    sqlite3_bind_int64(s,3,parent);
    sqlite3_bind_int(s,4,game);
    sqlite3_bind_text(s,5,profile,-1,SQLITE_STATIC);
    sqlite3_bind_text(s,6,baseline,-1,SQLITE_STATIC);
    sqlite3_bind_blob(s,7,a,SAVE_A,SQLITE_STATIC);
    sqlite3_bind_blob(s,8,b,SAVE_B,SQLITE_STATIC);
    sqlite3_bind_text(s,9,ha,-1,SQLITE_STATIC);
    sqlite3_bind_text(s,10,hb,-1,SQLITE_STATIC);
    sqlite3_bind_text(s,11,digest,-1,SQLITE_STATIC);
    int rc = sqlite3_step(s);
    sqlite3_finalize(s);
    if (rc != SQLITE_DONE || !restore(id,NULL,NULL)) goto fail;
    s = prepare("INSERT OR REPLACE INTO slots(slot,generation) VALUES(?,?)");
    if (!s) goto fail;
    sqlite3_bind_int(s,1,slot);
    sqlite3_bind_int64(s,2,id);
    rc = sqlite3_step(s);
    sqlite3_finalize(s);
    if (rc != SQLITE_DONE || !sql("COMMIT")) goto fail;
    parent = head = id;
    update_title();
    fprintf(stderr,"Saved SF%d slot %d generation %lld\n",game,slot,id);
    return 1;
fail:
    fprintf(stderr,"SF%d slot %d publication failed: %s\n",game,slot,sqlite3_errmsg(db));
    if (!sqlite3_get_autocommit(db)) sql("ROLLBACK");
    return 0;
}

// Never acknowledge a failed host save as successful. A live player can
// free disk space or switch to an empty slot without rerunning guest code.
int SavePublish(const Byte *a, const Byte *b)
{
    while (!publish(a,b)) {
        if (!window) return 0;
        int previous = slot, available = 0;
        for (int i = 1; i <= 99; i++) {
            slot = i;
            if (i != previous && current() == 0) { available = i; break; }
        }
        slot = previous;
        char text[256], other[64];
        snprintf(text,sizeof text,"Could not save Starflight %d in slot %d. Check disk space, "
                 "permissions and other running sessions. The current game is still in memory.",
                 game,slot);
        snprintf(other,sizeof other,"Save in empty slot %d",available);
        SDL_MessageBoxButtonData buttons[] = {
            {0,0,"End without saving"},
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,"Retry"},
            {0,2,other}
        };
        SDL_MessageBoxData box = {SDL_MESSAGEBOX_ERROR, window, "Save failed", text,
                                  available ? 3 : 2,buttons,NULL};
        int choice = -1;
        if (SDL_ShowMessageBox(&box,&choice) < 0 || choice <= 0) return 0;
        if (choice == 2) {
            slot = available;
            parent = head = 0;
        }
    }
    return 1;
}
