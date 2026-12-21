#ifndef REFERENCE_INPUT_H
#define REFERENCE_INPUT_H
#include <stdio.h>
#include <stdlib.h>

// Fixed-address readers cannot silently pad or truncate another edition.
// A matching length alone does not establish a matching revision.
static inline int TryReadReference(const char *path, unsigned char *dest, size_t length)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return 0;
    }
    size_t got = fread(dest, 1, length, file);
    int extra = fgetc(file);
    int failed = ferror(file);
    fclose(file);
    if (failed || got != length || extra != EOF) {
        fprintf(stderr, "%s: expected exactly %zu readable bytes\n", path, length);
        return 0;
    }
    return 1;
}

// Command-line analysis tools still fail fast on unsuitable input.
static inline void ReadReference(const char *path, unsigned char *dest, size_t length)
{
    if (!TryReadReference(path,dest,length)) exit(EXIT_FAILURE);
}
#endif
