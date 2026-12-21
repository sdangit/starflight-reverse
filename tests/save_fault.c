// Run only on a private copy. Intercept SQLite file operations in this
// process so each process death leaves a real journal for the next open.
#undef NDEBUG
#include <assert.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/emul/saves.h"
#include "../src/reference_input.h"

typedef struct {
    sqlite3_io_methods methods;
    const sqlite3_io_methods *original;
} Probe;
static int armed, count, target;
static int (*open_file)(sqlite3_vfs *, const char *, sqlite3_file *, int, int *);
static int (*delete_file)(sqlite3_vfs *, const char *, int);

static void boundary(void)
{
    if (armed && ++count == target) _Exit(73);
}

static int write_file(sqlite3_file *file, const void *data, int size, sqlite3_int64 pos)
{
    boundary();
    int result = ((Probe *)file->pMethods)->original->xWrite(file,data,size,pos);
    boundary();
    return result;
}

static int sync_file(sqlite3_file *file, int flags)
{
    boundary();
    int result = ((Probe *)file->pMethods)->original->xSync(file,flags);
    boundary();
    return result;
}

static int remove_journal(sqlite3_vfs *vfs, const char *path, int sync)
{
    boundary();
    int result = delete_file(vfs,path,sync);
    boundary();
    return result;
}

static int close_file(sqlite3_file *file)
{
    Probe *probe = (Probe *)file->pMethods;
    file->pMethods = probe->original;
    free(probe);
    return file->pMethods->xClose(file);
}

static int probe_open(sqlite3_vfs *vfs, const char *path, sqlite3_file *file, int flags, int *out)
{
    int rc = open_file(vfs,path,file,flags,out);
    if (rc != SQLITE_OK) return rc;
    Probe *probe = malloc(sizeof *probe);
    assert(probe);
    probe->original = file->pMethods;
    probe->methods = *file->pMethods;
    probe->methods.xWrite = write_file;
    probe->methods.xSync = sync_file;
    probe->methods.xClose = close_file;
    file->pMethods = &probe->methods;
    return rc;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    static unsigned char program[54183], a[SAVE_A], b[SAVE_B];
    ReadReference("starflt1-in/STARFLT.COM",program,sizeof program);
    ReadReference("starflt1-in/STARA.COM",a,sizeof a);
    ReadReference("starflt1-in/STARB.COM",b,sizeof b);
    sqlite3_vfs vfs = *sqlite3_vfs_find(NULL);
    vfs.zName = "save-test";
    open_file = vfs.xOpen;
    delete_file = vfs.xDelete;
    vfs.xOpen = probe_open;
    vfs.xDelete = remove_journal;
    assert(sqlite3_vfs_register(&vfs,1) == SQLITE_OK);
    SaveOptions opts = {.game=1,.slot=1,.directory=argv[1],.script="test"};
    assert(SaveMount(&opts,program,a,b));
    if (!strcmp(argv[2],"wait")) {
        puts("mounted");
        fflush(stdout);
        assert(getchar() == 'x');
    }
    target = atoi(argv[2]);
    // A distinctive pair. Both changes lie outside the guest's additive sum.
    a[131072+221] ^= 1;
    b[0x96fd] ^= 1;
    armed = 1;
    boundary();
    int ok = SavePublish(a,b);
    boundary();
    armed = 0;
    SaveClose();
    printf("%d\n",count);
    return ok ? 0 : 1;
}
