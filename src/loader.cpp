#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "loader.hpp"

/*
Binary file format (to be agreed with the assembler)
header:     magic | entry PC | text size | data size
text:       instruction words (32-bit each)
data:       initial data — float constants, global arrays, strings
*/

// void loader(char* path) {
//     FILE *f = fopen(path, "rb");
//     struct { uint32_t magic, entry, text_words, data_bytes; } h;
//     fread(&h, sizeof h, 1, f);                      // header
//     fread(imem, 4, h.text_words, f);                // program → instruction memory
//     fread(dmem + DATA_BASE, 1, h.data_bytes, f);    // initial data → its address in the memory map
//     fclose(f);

//     pc = h.entry;
//     reg[SP] = STACK_TOP;    // stack pointer per the memory map
//     reg[HP] = HEAP_BASE;    // heap pointer (MinCaml uses one for closures and arrays)
// }

bool loader(const char* path) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return false; }
    size_t n = fread(imem, 1, IMEM_WORDS * 4, f);       // image -> instruction memory only (board: DMEM not initialized)
    bool too_big = fgetc(f) != EOF;                     // bytes left past the sim IMEM
    fclose(f);
    if (too_big) {
        fprintf(stderr, "%s: program larger than sim IMEM (%d bytes)\n", path, IMEM_WORDS * 4);
        return false;
    }
    prog_bytes = (uint32_t)n;
    if (prog_bytes > BOARD_IMEM_BYTES) {                // board IMEM: 64 KiB = 16Ki instrs; a bigger program warns, runs on
        fprintf(stderr, "warning: program is %u bytes, board IMEM is %d bytes; it would not fit on the board\n",
                prog_bytes, BOARD_IMEM_BYTES);
        abnormal = true;                                // board fails: exit status 2 (run goes on)
    }
    pc = ENTRY;
    return true;
}
