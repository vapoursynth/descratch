// Vector type V for kernels_simd.h: 128 bit by default, 256 bit with DESCRATCH_AVX2, 512 bit with DESCRATCH_AVX512.
#include <immintrin.h>
#include <cstdint>
#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace {

inline int lowest_bit(uint32_t v) {
#if defined(_MSC_VER)
    unsigned long i;
    _BitScanForward(&i, v);
    return static_cast<int>(i);
#else
    return __builtin_ctz(v);
#endif
}

#if defined(DESCRATCH_AVX512)

struct V {
    typedef __m512i type;
    static constexpr int size = 64;
    static type load(const void *p) { return _mm512_loadu_si512(p); }
    static void store(void *p, type a) { _mm512_storeu_si512(p, a); }
    static type zero() { return _mm512_setzero_si512(); }
    static type set1(int a) { return _mm512_set1_epi8(static_cast<char>(a)); }
    static type subs(type a, type b) { return _mm512_subs_epu8(a, b); }
    static type min(type a, type b) { return _mm512_min_epu8(a, b); }
    static type or_(type a, type b) { return _mm512_or_si512(a, b); }
    static type and_(type a, type b) { return _mm512_and_si512(a, b); }
    static type andnot(type a, type b) { return _mm512_andnot_si512(a, b); }
    static type eq(type a, type b) { return _mm512_movm_epi8(_mm512_cmpeq_epi8_mask(a, b)); }
    static type select(type m, type a, type b) { return _mm512_ternarylogic_epi32(m, a, b, 0xCA); }
    static bool any(type a) { return _mm512_test_epi32_mask(a, a) != 0; }
    static int find(type m) {
        uint64_t bits = _mm512_movepi8_mask(m);
        uint32_t lo = static_cast<uint32_t>(bits), hi = static_cast<uint32_t>(bits >> 32);
        return lo ? lowest_bit(lo) : (hi ? 32 + lowest_bit(hi) : size);
    }
    static type lo16(type a) { return _mm512_unpacklo_epi8(a, zero()); }
    static type hi16(type a) { return _mm512_unpackhi_epi8(a, zero()); }
    static type add16(type a, type b) { return _mm512_add_epi16(a, b); }
    static type gt16(type a, type b) { return _mm512_movm_epi16(_mm512_cmpgt_epi16_mask(a, b)); }
    static type pack16(type a, type b) { return _mm512_packs_epi16(a, b); }

#elif defined(DESCRATCH_AVX2)

struct V {
    typedef __m256i type;
    static constexpr int size = 32;
    static type load(const void *p) { return _mm256_loadu_si256(static_cast<const __m256i *>(p)); }
    static void store(void *p, type a) { _mm256_storeu_si256(static_cast<__m256i *>(p), a); }
    static type zero() { return _mm256_setzero_si256(); }
    static type set1(int a) { return _mm256_set1_epi8(static_cast<char>(a)); }
    static type subs(type a, type b) { return _mm256_subs_epu8(a, b); }
    static type min(type a, type b) { return _mm256_min_epu8(a, b); }
    static type or_(type a, type b) { return _mm256_or_si256(a, b); }
    static type and_(type a, type b) { return _mm256_and_si256(a, b); }
    static type andnot(type a, type b) { return _mm256_andnot_si256(a, b); }
    static type eq(type a, type b) { return _mm256_cmpeq_epi8(a, b); }
    static type select(type m, type a, type b) { return _mm256_blendv_epi8(b, a, m); }
    static bool any(type a) { return !_mm256_testz_si256(a, a); }
    static int find(type m) {
        uint32_t bits = static_cast<uint32_t>(_mm256_movemask_epi8(m));
        return bits ? lowest_bit(bits) : size;
    }
    static type lo16(type a) { return _mm256_unpacklo_epi8(a, zero()); }
    static type hi16(type a) { return _mm256_unpackhi_epi8(a, zero()); }
    static type add16(type a, type b) { return _mm256_add_epi16(a, b); }
    static type gt16(type a, type b) { return _mm256_cmpgt_epi16(a, b); }
    static type pack16(type a, type b) { return _mm256_packs_epi16(a, b); }

#else

struct V {
    typedef __m128i type;
    static constexpr int size = 16;
    static type load(const void *p) { return _mm_loadu_si128(static_cast<const __m128i *>(p)); }
    static void store(void *p, type a) { _mm_storeu_si128(static_cast<__m128i *>(p), a); }
    static type zero() { return _mm_setzero_si128(); }
    static type set1(int a) { return _mm_set1_epi8(static_cast<char>(a)); }
    static type subs(type a, type b) { return _mm_subs_epu8(a, b); }
    static type min(type a, type b) { return _mm_min_epu8(a, b); }
    static type or_(type a, type b) { return _mm_or_si128(a, b); }
    static type and_(type a, type b) { return _mm_and_si128(a, b); }
    static type andnot(type a, type b) { return _mm_andnot_si128(a, b); }
    static type eq(type a, type b) { return _mm_cmpeq_epi8(a, b); }
    static type select(type m, type a, type b) { return or_(and_(m, a), andnot(m, b)); }
    static bool any(type a) { return _mm_movemask_epi8(eq(a, zero())) != 0xFFFF; }
    static int find(type m) {
        uint32_t bits = static_cast<uint32_t>(_mm_movemask_epi8(m));
        return bits ? lowest_bit(bits) : size;
    }
    static type lo16(type a) { return _mm_unpacklo_epi8(a, zero()); }
    static type hi16(type a) { return _mm_unpackhi_epi8(a, zero()); }
    static type add16(type a, type b) { return _mm_add_epi16(a, b); }
    static type gt16(type a, type b) { return _mm_cmpgt_epi16(a, b); }
    static type pack16(type a, type b) { return _mm_packs_epi16(a, b); }

#endif

    // mask of 2 * (a + b) > c + d + e + f, or < if less is set
    template<bool less>
    static type sharp(type a, type b, type c, type d, type e, type f) {
        type l0 = add16(lo16(a), lo16(b)), h0 = add16(hi16(a), hi16(b));
        type l1 = add16(add16(lo16(c), lo16(d)), add16(lo16(e), lo16(f)));
        type h1 = add16(add16(hi16(c), hi16(d)), add16(hi16(e), hi16(f)));
        l0 = add16(l0, l0);
        h0 = add16(h0, h0);
        return less ? pack16(gt16(l1, l0), gt16(h1, h0)) : pack16(gt16(l0, l1), gt16(h0, h1));
    }
};

} // namespace
