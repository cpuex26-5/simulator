#include "fpu.hpp"
#include <cmath>
#include <cstring>

// TODO(FPU): replace every function with the bit-exact model of the team's FPU.
// Host float rounds per IEEE 754; the hardware does not, so images will drift until replaced.

static float    f(uint32_t x) { float r; std::memcpy(&r, &x, 4); return r; }
static uint32_t u(float x)    { uint32_t r; std::memcpy(&r, &x, 4); return r; }

bool sign(uint32_t a) { return a>>31; }

uint32_t fpu_fadd (uint32_t a, uint32_t b) { return u(f(a) + f(b)); }
uint32_t fpu_fsub (uint32_t a, uint32_t b) { return u(f(a) - f(b)); }
uint32_t fpu_fmul (uint32_t a, uint32_t b) { return u(f(a) * f(b)); }
uint32_t fpu_fdiv (uint32_t a, uint32_t b) { return u(f(a) / f(b)); }
uint32_t fpu_fsqrt(uint32_t a)             { return u(std::sqrt(f(a))); }
uint32_t fpu_floor(uint32_t a)             { return u(std::floor(f(a))); }
uint32_t fpu_fsgnj(uint32_t a, uint32_t b) { return sign(b) ? a|(1u<<31) : a&~(1u<<31); }
uint32_t fpu_fsgnjn(uint32_t a, uint32_t b) { return sign(b) ? a&~(1u<<31) : a|(1u<<31); }
uint32_t fpu_fsgnjx(uint32_t a, uint32_t b) { return sign(b) ? a^(1u<<31) : a; }
uint32_t fpu_fmin (uint32_t a, uint32_t b) { return f(a) < f(b) ? a : b; }
uint32_t fpu_fmax (uint32_t a, uint32_t b) { return f(a) > f(b) ? a : b; }
bool     fpu_feq  (uint32_t a, uint32_t b) { return f(a) == f(b); }
bool     fpu_flt  (uint32_t a, uint32_t b) { return f(a) <  f(b); }
bool     fpu_fle  (uint32_t a, uint32_t b) { return f(a) <= f(b); }
int32_t  fpu_ftoi (uint32_t a)             { return (int32_t)std::lrintf(f(a)); }   // round to nearest
uint32_t fpu_itof (int32_t  i)             { return u((float)i); }
