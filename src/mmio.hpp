#pragma once            // guard: safe to include many times
#include <cstdint>
#include <cstddef>

// MMIO devices: UART + 7seg (addresses in sim.hpp).
// The host files stand in for the serial cable:
//   input file  (e.g. contest.sld) -> RX  -> program lw UART_RX_DATA
//     converted like server.py -d: .sld / .txt -> 4-byte little-endian words, else raw bytes
//   output file (e.g. out.ppm)     <- TX  <- program sw UART_TX_DATA
// With -i the server.py handshake is on: TX bytes up to and including the first 0xaa are dropped,
//   and RX stays empty (a read halts) until the program has sent that 0xaa. Without -i: no handshake.

// UART_STATUS bits
#define UART_RX_VALID   (1u << 0)   // an unread byte is waiting in RX
#define UART_TX_READY   (1u << 1)   // TX can take a new byte
#define UART_RX_ERROR   (1u << 2)   // framing error   (always 0 in sim)
#define UART_RX_OVERRUN (1u << 3)   // byte lost       (always 0 in sim)

// Open the host files. nullptr = stdin / stdout. Returns false if a file can't be opened.
bool mmio_init(const char *in_path, const char *out_path);
void mmio_close();                  // flush + close output

// UART
uint32_t uart_rx();                 // UART_RX_DATA read : next input byte
void     uart_tx(uint32_t byte);    // UART_TX_DATA write: byte to output
uint32_t uart_status();             // UART_STATUS  read : RX_VALID | TX_READY

bool     uart_aa_sent();            // the program has sent its 0xaa (handshake done)
size_t   uart_rx_size();            // total bytes of converted input (timing: RX FIFO overrun check)

// 7seg
void seven_seg(uint32_t v);         // SEVENSEG_DATA write: show v (stderr)
