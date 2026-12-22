// Runtime choice of the instruction set.
#include "kernels.h"

#if defined(DESCRATCH_X86)
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

extern const DeScratchKernels kernels_c;
#if defined(DESCRATCH_X86)
extern const DeScratchKernels kernels_sse2, kernels_avx2, kernels_avx512;

static void cpuid(int leaf, unsigned r[4]) {
#if defined(_MSC_VER)
    int t[4];
    __cpuidex(t, leaf, 0);
    for (int i = 0; i < 4; i++)
        r[i] = static_cast<unsigned>(t[i]);
#else
    __cpuid_count(leaf, 0, r[0], r[1], r[2], r[3]);
#endif
}

static unsigned xgetbv0() {
#if defined(_MSC_VER)
    return static_cast<unsigned>(_xgetbv(0));
#else
    unsigned lo, hi;
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    return lo;
#endif
}

// highest usable value of opt
static int detect_level() {
    unsigned r[4];
    cpuid(0, r);
    const unsigned max_leaf = r[0];
    cpuid(1, r);
    if (!((r[3] >> 26) & 1))
        return 0;
    const unsigned state = ((r[2] >> 27) & 1) ? xgetbv0() : 0;
    if (!((r[2] >> 28) & 1) || (state & 0x06) != 0x06)     // the OS saves XMM and YMM
        return 1;
    if (max_leaf < 7)
        return 1;
    cpuid(7, r);
    if (!((r[1] >> 5) & 1))
        return 1;
    const bool f = (r[1] >> 16) & 1, bw = (r[1] >> 30) & 1;
    return f && bw && (state & 0xE0) == 0xE0 ? 3 : 2;      // and the opmask and ZMM registers
}
#elif defined(DESCRATCH_NEON)
extern const DeScratchKernels kernels_neon;
#endif

const char *select_kernels(int opt, const DeScratchKernels **kernels) {
    if (opt < -1 || opt > 4)
        return "opt must be from -1 to 4!";
#if defined(DESCRATCH_X86)
    static const DeScratchKernels *const tables[] = { &kernels_c, &kernels_sse2, &kernels_avx2, &kernels_avx512 };
    static const int level = detect_level();
    if (opt == -1)
        opt = level;
    if (opt > level)
        return "the instruction set chosen with opt is not supported by this CPU!";
    *kernels = tables[opt];
#elif defined(DESCRATCH_NEON)
    if (opt > 0 && opt < 4)
        return "the instruction set chosen with opt is not supported by this CPU!";
    *kernels = opt == 0 ? &kernels_c : &kernels_neon;
#else
    if (opt > 0)
        return "the instruction set chosen with opt is not supported by this CPU!";
    *kernels = &kernels_c;
#endif
    return nullptr;
}
