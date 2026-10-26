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
    size_t n = fread(dmem, 1, DMEM_BYTES, f);           // whole image -> data memory (begin at 0x0)
    fclose(f);
    memcpy((uint8_t *)imem, dmem,
           n < IMEM_WORDS * 4 ? n : IMEM_WORDS * 4);    // same image -> instruction memory

    pc = ENTRY;
    reg[SP] = STACK_TOP;
    reg[HP] = HEAP_BASE;
    return true;
}
