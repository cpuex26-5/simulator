#pragma once            // guard: safe to include many times
#include <cstdint>

// Floating-point primitives on raw 32-bit patterns.
// MUST end up bit-exact with the team's FPU hardware (FPU係's C model).
// fpu.cpp currently holds host-float PLACEHOLDERS so the simulator runs.

uint32_t fpu_fadd (uint32_t a, uint32_t b);
uint32_t fpu_fsub (uint32_t a, uint32_t b);
uint32_t fpu_fmul (uint32_t a, uint32_t b);
uint32_t fpu_fdiv (uint32_t a, uint32_t b);
uint32_t fpu_fsqrt(uint32_t a);
uint32_t fpu_floor(uint32_t a);
uint32_t fpu_fsgnj(uint32_t a, uint32_t b);
uint32_t fpu_fsgnjn(uint32_t a, uint32_t b);
uint32_t fpu_fsgnjx(uint32_t a, uint32_t b);
uint32_t fpu_fmin (uint32_t a, uint32_t b);
uint32_t fpu_fmax (uint32_t a, uint32_t b);
bool     fpu_feq  (uint32_t a, uint32_t b);
bool     fpu_flt  (uint32_t a, uint32_t b);
bool     fpu_fle  (uint32_t a, uint32_t b);
int32_t  fpu_ftoi (uint32_t a);             // fcvt.w.s
uint32_t fpu_itof (int32_t  i);             // fcvt.s.w
