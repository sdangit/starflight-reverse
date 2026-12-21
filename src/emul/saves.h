#ifndef SAVES_H
#define SAVES_H

enum { SAVE_A = 256000, SAVE_B = 362496 };
enum { VIDEO_VGA, VIDEO_EGA, VIDEO_CGA };
typedef struct {
    int game, slot, fresh, list, temporary, smoke, dev, video;
    const char *directory, *script, *record, *playback;
    long long generation;
} SaveOptions;

// One store per process. Mount replaces the two RAM images only after
// validation. The program and original files are never opened for writing.
int SaveArguments(SaveOptions *opts, int game, int argc, char **argv);
int SaveMount(const SaveOptions *opts, const unsigned char *program,
              unsigned char *a, unsigned char *b);
int SavePublish(const unsigned char *a, const unsigned char *b);
struct SDL_Window;
void SaveAttachWindow(struct SDL_Window *window);
long long SaveGeneration(void);
void SaveClose(void);

#endif
