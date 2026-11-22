#include "mmio.hpp"
#include "sim.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <climits>
#include <string>
#include <vector>
#include <sstream>

// ---- state ----
#define SPIN_LIMIT 1000000          // STATUS reads at EOF with no byte before we call it a hang
#define SLD_MAX_WORDS 4096          // reader.py SLD max_n_words

static std::vector<uint8_t> rx_buf; // whole RX input, already converted like server.py (empty = no -i)
static size_t rx_pos = 0;           // next byte of rx_buf to hand out
static FILE *uart_out = nullptr;    // TX sink    (default stdout)
static uint64_t rx_spin = 0;        // consecutive STATUS reads with RX at EOF
static bool handshake = false;      // -i given: server.py mode, program must send 0xaa before RX works
static bool aa_sent = false;        // the program has sent its 0xaa

// ---- helpers ----

// True if a byte is waiting (no -i: rx_buf is empty, RX never valid).
static bool rx_has_byte() {
    return rx_pos < rx_buf.size();
}

// ---- input conversion: same bytes as cpuex-v1.6/server/reader.py data_reader ----
//   .sld -> SLD grammar, each word as 4-byte little-endian int32 / float32 (sld_reader)
//   .txt -> each word as float32 little-endian                            (txt_reader)
//   else -> file bytes as they are                                        (bin_reader)

// 4 bytes, little-endian (server.py default -e little)
static void push_word(uint32_t w) {
    for (int k = 0; k < 4; k++) rx_buf.push_back((uint8_t)(w >> (8 * k)));
}

// Python int(t) -> struct.pack('<i'). False if t is not a whole int32.
static bool push_int(const std::string &t, long &v) {
    char *e;
    errno = 0;
    v = strtol(t.c_str(), &e, 10);
    if (e == t.c_str() || *e || errno || v < INT32_MIN || v > INT32_MAX) return false;
    push_word((uint32_t)(int32_t)v);
    return true;
}

// Python float(t) -> struct.pack('<f'): parse as double first, then round to float (same rounding as Python)
static bool push_float(const std::string &t) {
    char *e;
    double d = strtod(t.c_str(), &e);
    if (e == t.c_str() || *e) return false;
    float f = (float)d;
    uint32_t w;
    memcpy(&w, &f, 4);
    push_word(w);
    return true;
}

// whitespace-separated words (Python str.split())
static std::vector<std::string> split_words(const std::string &text) {
    std::vector<std::string> w;
    std::istringstream in(text);
    for (std::string t; in >> t; ) w.push_back(t);
    return w;
}

// SLD grammar (reader.py SLD): env, objects, AND-network, OR-network; words after the OR-network are ignored
static bool sld_convert(const std::string &text, const char *path) {
    std::vector<std::string> tok = split_words(text);
    size_t i = 0;
    bool ok = true;

    // next word as int (is_int) or float, pushed to rx_buf. Returns the int value (0 for float),
    // -1 after an error, so every `!= -1` loop below stops.
    auto word = [&](bool is_int) -> long {
        if (!ok) return -1;
        const char *kind = is_int ? "an int" : "a float";
        if (i >= SLD_MAX_WORDS) { fprintf(stderr, "%s: too many sld words (max %d)\n", path, SLD_MAX_WORDS); ok = false; return -1; }
        if (i >= tok.size())    { fprintf(stderr, "%s: failed to read %s (word %zu)\n", path, kind, i); ok = false; return -1; }
        const std::string &t = tok[i++];
        long v = 0;
        if (is_int ? !push_int(t, v) : !push_float(t)) {
            fprintf(stderr, "%s: word %zu \"%s\" is not %s\n", path, i - 1, t.c_str(), kind);
            ok = false;
            return -1;
        }
        return v;
    };
    auto rd_int   = [&] { return word(true); };
    auto rd_float = [&] { word(false); };
    auto rd_vec3  = [&] { rd_float(); rd_float(); rd_float(); };

    // env: screen pos, screen rotation x2, n_lights (float!), light rotation x2, beam
    rd_vec3();
    for (int k = 0; k < 6; k++) rd_float();

    // objects, texture -1 = end
    while (rd_int() != -1) {
        rd_int();                   // form
        rd_int();                   // refltype
        long is_rot = rd_int();     // isrot_p
        rd_vec3();                  // abc
        rd_vec3();                  // xyz
        rd_float();                 // is_invert
        rd_float(); rd_float();     // refl_param
        rd_vec3();                  // color
        if (is_rot != 0) rd_vec3(); // rot
    }

    // AND-network, then OR-network: lists of ints, each ended by -1, the whole network ended by -1
    for (int net = 0; net < 2; net++)
        while (rd_int() != -1)
            while (rd_int() != -1) {}

    return ok;
}

// .txt: every word is a float32
static bool txt_convert(const std::string &text, const char *path) {
    for (const std::string &t : split_words(text))
        if (!push_float(t)) { fprintf(stderr, "%s: \"%s\" is not a float\n", path, t.c_str()); return false; }
    return true;
}

// Read the -i file into rx_buf, converted by extension like server.py -d.
static bool rx_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return false; }
    std::string raw;
    char b[1 << 16];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0; ) raw.append(b, n);
    fclose(f);

    const char *dot = strrchr(path, '.');           // reader.py: name.rsplit('.', 1)[-1]
    std::string ext = dot ? dot + 1 : path;
    if (ext == "sld") return sld_convert(raw, path);
    if (ext == "txt") return txt_convert(raw, path);
    rx_buf.assign(raw.begin(), raw.end());          // anything else: raw bytes
    return true;
}

// ---- setup ----

bool mmio_init(const char *in_path, const char *out_path) {
    uart_out = stdout;
    handshake = in_path != nullptr;
    aa_sent = false;
    if (in_path && !rx_load(in_path)) return false;
    if (out_path && !(uart_out = fopen(out_path, "wb"))) {   // binary-clean for PPM
        perror(out_path);
        return false;
    }
    return true;
}

void mmio_close() {
    if (handshake && !aa_sent)
        fprintf(stderr, "uart: program never sent 0xaa; server.py would still be waiting (-o output empty)\n");
    handshake = aa_sent = false;
    if (uart_out) fflush(uart_out);
    if (uart_out && uart_out != stdout) fclose(uart_out);
    uart_out = nullptr;
    rx_buf.clear();
    rx_pos = 0;
}

// ---- UART ----

uint32_t uart_rx() {
    if (handshake && !aa_sent) {    // server.py wait_for_0xaa: it sends nothing before the 0xaa
        fprintf(stderr, "uart: program reads RX before sending 0xaa; server.py would wait forever (pc=0x%08x), halting\n", pc);
        halted = true;
        return 0;
    }
    if (!rx_has_byte()) {           // board: RX_DATA read blocks until a byte comes, so with no input left it hangs
        fprintf(stderr, "uart: program waits for input but input is at EOF (pc=0x%08x), halting\n", pc);
        halted = true;
        return 0;
    }
    rx_spin = 0;
    return rx_buf[rx_pos++];
}

void uart_tx(uint32_t byte) {
    if (handshake && !aa_sent) {    // server.py drops every byte up to and including the first 0xaa
        if ((byte & 0xff) == 0xaa) aa_sent = true;
        return;
    }
    fputc((int)(byte & 0xff), uart_out);
}

uint32_t uart_status() {
    uint32_t s = UART_TX_READY;     // always ready for now (TX busy time = timing model, later)
    if ((!handshake || aa_sent) && rx_has_byte()) {
        s |= UART_RX_VALID;
        rx_spin = 0;
    } else if (++rx_spin >= SPIN_LIMIT) {   // polling RX forever with nothing left
        fprintf(stderr, "uart: program waits for input but input is at EOF (pc=0x%08x), halting\n", pc);
        halted = true;
    }
    return s;                       // RX_ERROR / RX_OVERRUN never set in sim
}

bool   uart_aa_sent()  { return aa_sent; }
size_t uart_rx_size()  { return rx_buf.size(); }

// ---- 7seg ----

void seven_seg(uint32_t v) {
    fprintf(stderr, "[7seg] %u (0x%08x)\n", v, v);   // stderr: stdout may carry program output
}
