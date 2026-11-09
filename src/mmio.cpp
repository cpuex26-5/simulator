#include "mmio.hpp"
#include "sim.hpp"
#include <cstdio>

// ---- state ----
#define RX_EMPTY (-2)               // peek buffer empty (EOF is -1, so it can't mean empty)
#define SPIN_LIMIT 1000000          // STATUS reads at EOF with no byte before we call it a hang

static FILE *uart_in  = nullptr;    // RX source  (nullptr = no input; stdin belongs to the debugger)
static FILE *uart_out = nullptr;    // TX sink    (default stdout)
static int   rx_next  = RX_EMPTY;   // peek buffer: RX_EMPTY, EOF, or one byte 0..255
static uint64_t rx_spin = 0;        // consecutive STATUS reads with RX at EOF

// ---- helpers ----

// Fill the peek buffer if empty. True if a byte (not EOF) is waiting.
static bool rx_has_byte() {
    if (!uart_in) return false;     // no -i: RX never valid
    if (rx_next == RX_EMPTY) rx_next = fgetc(uart_in);
    return rx_next != EOF;
}

// ---- setup ----

bool mmio_init(const char *in_path, const char *out_path) {
    uart_out = stdout;
    if (in_path && !(uart_in = fopen(in_path, "rb"))) {
        perror(in_path);
        return false;
    }
    if (out_path && !(uart_out = fopen(out_path, "wb"))) {   // binary-clean for PPM
        perror(out_path);
        return false;
    }
    return true;
}

void mmio_close() {
    if (uart_out) fflush(uart_out);
    if (uart_in) fclose(uart_in);
    if (uart_out && uart_out != stdout) fclose(uart_out);
    uart_in = uart_out = nullptr;
}

// ---- UART ----

uint32_t uart_rx() {
    if (!rx_has_byte()) {           // program read RX without checking RX_VALID
        fprintf(stderr, "uart_rx: no input left (pc=0x%08x), returning 0\n", pc);
        return 0;                   // keep EOF in the buffer: later reads see it too
    }
    uint32_t v = (uint32_t)rx_next;
    rx_next = RX_EMPTY;
    rx_spin = 0;
    return v;
}

void uart_tx(uint32_t byte) {
    fputc((int)(byte & 0xff), uart_out);
}

uint32_t uart_status() {
    uint32_t s = UART_TX_READY;     // always ready for now (TX busy time = timing model, later)
    if (rx_has_byte()) {
        s |= UART_RX_VALID;
        rx_spin = 0;
    } else if (++rx_spin >= SPIN_LIMIT) {   // polling RX forever with nothing left
        fprintf(stderr, "uart: program waits for input but input is at EOF (pc=0x%08x), halting\n", pc);
        halted = true;
    }
    return s;                       // RX_ERROR / RX_OVERRUN never set in sim
}

// ---- 7seg ----

void seven_seg(uint32_t v) {
    fprintf(stderr, "[7seg] %u (0x%08x)\n", v, v);   // stderr: stdout may carry program output
}
