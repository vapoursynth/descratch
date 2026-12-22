#pragma once

#include <cstddef>
#include <cstdint>

typedef uint8_t BYTE;

#ifndef VS_RESTRICT
#if defined(_MSC_VER)
#define VS_RESTRICT __restrict
#else
#define VS_RESTRICT __restrict__
#endif
#endif

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define DESCRATCH_X86
#elif defined(__aarch64__) || defined(_M_ARM64)
#define DESCRATCH_NEON
#endif

constexpr BYTE SD_NULL = 0;
constexpr BYTE SD_EXTREM = 1;
constexpr BYTE SD_TESTED = 2;
constexpr BYTE SD_GOOD = 4;
constexpr BYTE SD_REJECT = 8;

// The scratch map must be readable this many bytes past its end (one vector of the widest instruction set).
constexpr int SCRATCHDATA_PADDING = 64;

// The processing stages in the order they run. The scratch map has no gap between its rows.
struct DeScratchKernels {
    const char *name;
    // mindif > 0: dark scratches, mindif < 0: bright ones
    void (*get_extrems)(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int maxwidth);
    void (*remove_min_extrems)(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int removewidth);
    void (*close_gaps)(BYTE *VS_RESTRICT d, int rows, int height, int maxgap);
    void (*test_scratches)(BYTE *VS_RESTRICT d, int rows, int height, int maxwidth, int minlens, int maxlens, float maxangle);
    void (*mark_scratches)(BYTE *VS_RESTRICT dest_data, ptrdiff_t dest_pitch, ptrdiff_t row_size, int height, BYTE *VS_RESTRICT scratchdata, BYTE mask, BYTE value);
    void (*remove_scratches)(const BYTE *VS_RESTRICT src_data, ptrdiff_t src_pitch, BYTE *VS_RESTRICT dest_data, ptrdiff_t dest_pitch,
        const BYTE *VS_RESTRICT blured_data, ptrdiff_t blured_pitch, int row_size, int height, BYTE *VS_RESTRICT d,
        int maxwidth, int keep100, int border);
};

// opt: -1 best available, 0 C, 1 SSE2, 2 AVX2, 3 AVX-512, 4 NEON. Returns an error text or nullptr.
const char *select_kernels(int opt, const DeScratchKernels **kernels);
