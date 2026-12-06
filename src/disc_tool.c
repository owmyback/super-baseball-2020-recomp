/* sb2020_disc: what the runtime sees of a disc image.
 *   sb2020_disc IMAGE                 list the audio tracks
 *   sb2020_disc IMAGE --wav N OUT     write audio track N as a WAV file
 *   sb2020_disc IMAGE --file NAME OUT copy a file from the data track */
#include "disc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(FILE *f, uint32_t v) { for (int i = 0; i < 4; i++) fputc((int)(v >> (8 * i)) & 0xFF, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 0xFF, f); fputc(v >> 8, f); }

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s IMAGE [--wav TRACK OUT.wav | --file NAME OUT]\n", argv[0]);
        return 2;
    }
    ng_cd_disc_t d;
    if (disc_open(argv[1], &d)) return 1;
    int rc = 0;
    if (argc == 2) {
        uint32_t total = 0;
        for (int t = 1; t < 100; t++) {
            uint32_t n = d.audio_frames(d.user, t);
            if (!n) continue;
            total += n;
            printf("track %2d  %6u frames  %2u:%02u.%02u\n", t, n, n / 75 / 60, n / 75 % 60, n % 75 * 100 / 75);
        }
        printf("audio: %u:%02u\n", total / 75 / 60, total / 75 % 60);
    } else if (argc == 5 && !strcmp(argv[2], "--wav")) {
        int t = atoi(argv[3]);
        uint32_t n = d.audio_frames(d.user, t);
        FILE *f = n ? fopen(argv[4], "wb") : NULL;
        if (!f) { fprintf(stderr, "error: no audio track %d, or cannot write %s\n", t, argv[4]); rc = 1; }
        else {
            uint32_t bytes = n * 2352;
            fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
            put32(f, 16); put16(f, 1); put16(f, 2); put32(f, 44100); put32(f, 44100 * 4); put16(f, 4); put16(f, 16);
            fwrite("data", 1, 4, f); put32(f, bytes);
            int16_t s[1176];
            for (uint32_t i = 0; i < n && !rc; i++) {
                if (d.read_audio(d.user, t, i, s)) { fprintf(stderr, "error: frame %u unreadable\n", i); rc = 1; }
                for (int k = 0; k < 1176; k++) put16(f, (uint16_t)s[k]);
            }
            fclose(f);
        }
    } else if (argc == 5 && !strcmp(argv[2], "--file")) {
        size_t size;
        uint8_t *data = d.read_file(d.user, argv[3], &size);
        FILE *f = data ? fopen(argv[4], "wb") : NULL;
        if (!f) { fprintf(stderr, "error: no file %s, or cannot write %s\n", argv[3], argv[4]); rc = 1; }
        else { fwrite(data, 1, size, f); fclose(f); }
        free(data);
    } else {
        fprintf(stderr, "error: unknown arguments\n");
        rc = 2;
    }
    d.close(d.user);
    return rc;
}
