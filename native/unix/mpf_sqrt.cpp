// mpf_math.cpp's square root, on Windows mpf_math_asm.asm: the processor's own instruction (sqrtsd, fsqrt), which IEEE 754
// requires to be correctly rounded: the same bits on x86-64 and ARM64.
extern "C" double mpf_sqrt(double x) { return __builtin_sqrt(x); }
