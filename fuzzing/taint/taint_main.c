/* Driver of a taint build (taint_build.py), compiled with DataFlowSanitizer:
 *
 *   TAINT_OUT=SITES DFSAN_OPTIONS=strict_data_dependencies=0 TARGET INPUT LABELS
 *
 * runs the harness once on INPUT, byte i carrying the label bits LABELS[i]
 * (a file one byte per input byte; 0 leaves the byte unlabelled), and
 * taint_hooks.c writes SITES. strict_data_dependencies=0 gives memcmp and
 * strcmp results the labels of the bytes they compared. */

#include <sanitizer/dfsan_interface.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int                       LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
__attribute__((weak)) int LLVMFuzzerInitialize(int *argc, char ***argv);

/* Custom mutators link against libFuzzer's; a replay never mutates. */
size_t LLVMFuzzerMutate(uint8_t *data, size_t size, size_t max_size)
{
    (void) data;
    (void) max_size;
    return size;
}

static uint8_t *slurp(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        perror(path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    *size = (size_t) ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(*size ? *size : 1);
    if (fread(buf, 1, *size, f) != *size) {
        perror(path);
        exit(2);
    }
    fclose(f);
    return buf;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s INPUT LABELS\n", argv[0]);
        return 2;
    }
    size_t   size, nlabels;
    uint8_t *data   = slurp(argv[1], &size);
    uint8_t *labels = slurp(argv[2], &nlabels);
    for (size_t i = 0; i < size && i < nlabels; i++) {
        if (labels[i]) {
            dfsan_set_label(labels[i], data + i, 1);
        }
    }
    if (LLVMFuzzerInitialize) {
        LLVMFuzzerInitialize(&argc, &argv);
    }
    LLVMFuzzerTestOneInput(data, size);
    return 0;
}
