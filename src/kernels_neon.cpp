#include <arm_neon.h>

namespace {

struct V {
    typedef uint8x16_t type;
    static constexpr int size = 16;
    static type load(const uint8_t *p) { return vld1q_u8(p); }
    static void store(uint8_t *p, type a) { vst1q_u8(p, a); }
    static type zero() { return vdupq_n_u8(0); }
    static type set1(int a) { return vdupq_n_u8(static_cast<uint8_t>(a)); }
    static type subs(type a, type b) { return vqsubq_u8(a, b); }
    static type min(type a, type b) { return vminq_u8(a, b); }
    static type or_(type a, type b) { return vorrq_u8(a, b); }
    static type and_(type a, type b) { return vandq_u8(a, b); }
    static type andnot(type a, type b) { return vbicq_u8(b, a); }
    static type eq(type a, type b) { return vceqq_u8(a, b); }
    static type select(type m, type a, type b) { return vbslq_u8(m, a, b); }
    static bool any(type a) { return vmaxvq_u8(a) != 0; }
    static int find(type m) {
        // 4 bits per byte
        uint64_t bits = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(m), 4)), 0);
        return bits ? __builtin_ctzll(bits) >> 2 : size;
    }

    // mask of 2 * (a + b) > c + d + e + f, or < if less is set
    template<bool less>
    static type sharp(type a, type b, type c, type d, type e, type f) {
        uint16x8_t l0 = vshlq_n_u16(vaddl_u8(vget_low_u8(a), vget_low_u8(b)), 1);
        uint16x8_t h0 = vshlq_n_u16(vaddl_high_u8(a, b), 1);
        uint16x8_t l1 = vaddq_u16(vaddl_u8(vget_low_u8(c), vget_low_u8(d)), vaddl_u8(vget_low_u8(e), vget_low_u8(f)));
        uint16x8_t h1 = vaddq_u16(vaddl_high_u8(c, d), vaddl_high_u8(e, f));
        return less ? vcombine_u8(vmovn_u16(vcltq_u16(l0, l1)), vmovn_u16(vcltq_u16(h0, h1)))
                    : vcombine_u8(vmovn_u16(vcgtq_u16(l0, l1)), vmovn_u16(vcgtq_u16(h0, h1)));
    }
};

} // namespace

#include "kernels_simd.h"

DESCRATCH_KERNEL_TABLE(kernels_neon, "NEON")
