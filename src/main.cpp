#include <cstdint>
#include <stdlib.h>
#include "sim.hpp"
#include "loader.hpp"
#include "decode.hpp"
#include "execute.hpp"
#include "fpu.hpp"
#include "timing.hpp"
#include "log.hpp"
#include "debug.hpp"
using namespace std;

uint32_t imem[IMEM_WORDS];          // program instruction memory
uint8_t *dmem;                      // data: dmem = calloc(DMEM_BYTES, 1);
uint32_t reg[32], freg[32], pc;
bool halted;

int main(int argc, char **argv)
{
    Timing timing;
    Log log;
    OptConfig opt;              // config in opt.cfg
    Debugger dbg;

    dmem = (uint8_t*) calloc(DMEM_BYTES, 1);
    if (argc < 2) { fprintf(stderr, "usage: %s <program.bin>\n", argv[0]); exit(1); }
    loader(argv[1]);

    while (!halted) { // loop: fetch -> decode -> debug -> execute -> stats -> log
        // fetch
        if (pc >> 2 >= IMEM_WORDS) { fprintf(stderr, "pc out of IMEM: 0x%08x\n", pc); break; }
        uint32_t inst = imem[pc >> 2];

        // decode
        Decoded d = decode(inst);

        // debug: break at a specified pc or mem (spike pc, gdb mem)
        // [ until pc <addr> ] [ watch <addr> ] [ awatch <addr> ]
        if (opt.debug) { dbg.check_break(d); if (dbg.step && !dbg.prompt(d)) break; }

        // execute
        ExecInfo info = execute(d);

        // stats count: cycle, cache hit rate
        if (opt.timing) timing.account(d, info);

        // log all execution (instruction and memory write) to cout
        // use: ./sim fib.bin > trace.log
        if (opt.log) log.commit(d, info, timing.cycle);
    }
}