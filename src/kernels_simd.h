// Vector versions of the stages, included once per instruction set after its vector type V is defined.
// Everything here has internal linkage and avoids inline library functions: code built for one instruction set
// must never be the copy the linker keeps for another.
//
// V provides: size, type, load, store, zero, set1, subs (unsigned saturating), min, or_, and_, andnot (~a & b), eq,
// select (mask, a, b), any (any bit set), sharp (compares sums of bytes), find (first set byte of a mask, or size).
#include "kernels.h"

namespace {

typedef V::type Vec;

inline int absi(int a) {
    return a < 0 ? -a : a;
}

inline int clamp_u8(int a) {
    return a < 0 ? 0 : (a > 255 ? 255 : a);
}

// first position in [pos, limit) with this value, else limit; may read up to one vector past limit
inline int find_value(const BYTE *d, int pos, int limit, Vec value) {
    for (; pos < limit; pos += V::size) {
        int i = V::find(V::eq(V::load(d + pos), value));
        if (i < V::size)
            return pos + i < limit ? pos + i : limit;
    }
    return limit;
}

// Extremum test at distance r. white swaps the direction of all differences.
template<bool white>
inline bool is_extrem(const BYTE *s, int r, int mindif, int asym) {
    int sign = white ? -1 : 1;
    return sign * (s[-r] - s[0]) > mindif && sign * (s[r] - s[0]) > mindif
        && absi(s[-r - 1] - s[r + 1]) <= asym
        && sign * (2 * (s[-r] + s[r]) - (s[-r + 1] + s[r - 1] + s[-r - 1] + s[r + 1])) > 0;
}

// Same for V::size pixels. Returns false, with mask unset, if there is no extremum among them.
template<bool white>
inline bool extrem_mask(const BYTE *s, int r, Vec mindif, Vec asym, Vec &mask) {
    Vec c = V::load(s), l = V::load(s - r), rr = V::load(s + r);
    Vec dl = white ? V::subs(c, l) : V::subs(l, c);
    Vec dr = white ? V::subs(c, rr) : V::subs(rr, c);
    Vec far_enough = V::subs(V::min(dl, dr), mindif); // nonzero where both differences exceed mindif
    Vec lo = V::load(s - r - 1), ro = V::load(s + r + 1);
    Vec too_asym = V::subs(V::or_(V::subs(lo, ro), V::subs(ro, lo)), asym);
    Vec m = V::andnot(V::eq(far_enough, V::zero()), V::eq(too_asym, V::zero()));
    if (!V::any(m))
        return false;
    mask = V::and_(m, V::template sharp<white>(l, rr, V::load(s - r + 1), V::load(s + r - 1), lo, ro));
    return true;
}

template<bool white>
void get_extrems_t(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int r) {
    const Vec vmindif = V::set1(clamp_u8(mindif)), vasym = V::set1(clamp_u8(asym)), extrem = V::set1(SD_EXTREM);
    const int start = r + 1, end = row_size - r - 1;

    for (int h = 0; h < height; h++) {
        for (int x = 0; x < start; x++)
            d[x] = SD_NULL;
        if (end - start >= V::size) {
            for (int x = start; x < end; x += V::size) {
                if (x > end - V::size)
                    x = end - V::size;  // the last vector overlaps the one before
                Vec m;
                V::store(d + x, extrem_mask<white>(s + x, r, vmindif, vasym, m) ? V::and_(m, extrem) : V::zero());
            }
        } else {
            for (int x = start; x < end; x++)
                d[x] = is_extrem<white>(s + x, r, mindif, asym) ? SD_EXTREM : SD_NULL;
        }
        for (int x = end; x < row_size; x++)
            d[x] = SD_NULL;
        s += src_pitch;
        d += row_size;
    }
}

template<bool white>
void remove_min_extrems_t(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int r) {
    const Vec vmindif = V::set1(clamp_u8(mindif)), vasym = V::set1(clamp_u8(asym));
    const int start = r + 1, end = row_size - r - 1;

    for (int h = 0; h < height; h++) {
        if (end - start >= V::size) {
            for (int x = start; x < end; x += V::size) {
                if (x > end - V::size)
                    x = end - V::size;
                Vec old = V::load(d + x), m;
                if (V::any(old) && extrem_mask<white>(s + x, r, vmindif, vasym, m))
                    V::store(d + x, V::andnot(m, old));
            }
        } else {
            for (int x = start; x < end; x++) {
                if (is_extrem<white>(s + x, r, mindif, asym))
                    d[x] = SD_NULL;
            }
        }
        s += src_pitch;
        d += row_size;
    }
}

void get_extrems(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int maxwidth) {
    if (mindif > 0)
        get_extrems_t<false>(s, src_pitch, row_size, height, d, mindif, asym, (maxwidth + 1) / 2);
    else
        get_extrems_t<true>(s, src_pitch, row_size, height, d, -mindif, asym, (maxwidth + 1) / 2);
}

void remove_min_extrems(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int removewidth) {
    if (mindif > 0)
        remove_min_extrems_t<false>(s, src_pitch, row_size, height, d, mindif, asym, (removewidth + 1) / 2);
    else
        remove_min_extrems_t<true>(s, src_pitch, row_size, height, d, -mindif, asym, (removewidth + 1) / 2);
}

// The map holds only SD_NULL and SD_EXTREM here, and only rows already visited are written.
void close_gaps(BYTE *VS_RESTRICT d, int rows, int height, int maxgap) {
    if (maxgap < 2)
        return;
    for (int h = maxgap; h < height; h++) {
        BYTE *row = d + static_cast<ptrdiff_t>(h) * rows;
        if (rows >= V::size) {
            for (int x = 0; x < rows; x += V::size) {
                if (x > rows - V::size)
                    x = rows - V::size;
                Vec v = V::load(row + x);
                if (!V::any(v))
                    continue;
                BYTE *p = row + x;
                for (int j = 1; j < maxgap; j++) {
                    p -= rows;
                    V::store(p, V::or_(V::load(p), v));
                }
            }
        } else {
            for (int x = 0; x < rows; x++) {
                if (row[x] == SD_EXTREM) {
                    for (int j = 1; j < maxgap; j++)
                        row[x - static_cast<ptrdiff_t>(j) * rows] = SD_EXTREM;
                }
            }
        }
    }
}

// Follows a scratch down from p (column r), turning maskold into masknew. Returns its length.
inline int trace_scratch(BYTE *p, int r, int rows, int max_len, int maxwidth, float maxangle, BYTE maskold, BYTE masknew) {
    int col = r + 1;    // centered to scratch for maxwidth=3
    p -= r;             // start of the row
    int len;
    for (len = 0; len < max_len; len++) {
        BYTE *c = p + col;
        int found = -1;
        if (maxwidth >= 3) {
            if (c[-2] == maskold) {
                c[-2] = masknew;
                found = col - 2;
            }
            if (c[2] == maskold) {
                c[2] = masknew;
                found = col + 2;
            }
        }
        if (c[-1] == maskold) {
            c[-1] = masknew;
            found = col - 1;
        }
        if (c[1] == maskold) {
            c[1] = masknew;
            found = col + 1;
        }
        if (c[0] == maskold) {
            c[0] = masknew;
            found = col;
        }
        // extrema keep clear of the row ends, so found never leaves the row
        if (found < 0 || !(maxwidth + len * maxangle / 57 > absi(found - r)))
            break;      // gap or angle too large: end of the scratch
        col = found;
        p += rows;
    }
    return len;
}

void test_scratches(BYTE *VS_RESTRICT d, int rows, int height, int maxwidth, int minlens, int maxlens, float maxangle) {
    const Vec extrem = V::set1(SD_EXTREM);
    for (int h = 0; h < height; h++) {
        for (int r = find_value(d, 2, rows - 2, extrem); r < rows - 2; r = find_value(d, r + 1, rows - 2, extrem)) {
            int len = trace_scratch(d + r, r, rows, height - h, maxwidth, maxangle, SD_EXTREM, SD_TESTED);
            trace_scratch(d + r, r, rows, height - h, maxwidth, maxangle, SD_TESTED, len >= minlens && len <= maxlens ? SD_GOOD : SD_REJECT);
        }
        d += rows;
    }
}

void mark_scratches(BYTE *VS_RESTRICT dest_data, ptrdiff_t dest_pitch, ptrdiff_t row_size, int height, BYTE *VS_RESTRICT scratchdata, BYTE mask, BYTE value) {
    const Vec vmask = V::set1(mask), vvalue = V::set1(value);
    for (int h = 0; h < height; h++) {
        ptrdiff_t x = 0;
        for (; x <= row_size - V::size; x += V::size) {
            Vec m = V::eq(V::load(scratchdata + x), vmask);
            if (V::any(m))
                V::store(dest_data + x, V::select(m, vvalue, V::load(dest_data + x)));
        }
        for (; x < row_size; x++) {
            if (scratchdata[x] == mask)
                dest_data[x] = value;
        }
        dest_data += dest_pitch;
        scratchdata += row_size;
    }
}

void remove_scratches(const BYTE *VS_RESTRICT src_data, ptrdiff_t src_pitch, BYTE *VS_RESTRICT dest_data, ptrdiff_t dest_pitch,
    const BYTE *VS_RESTRICT blured_data, ptrdiff_t blured_pitch, int row_size, int height, BYTE *VS_RESTRICT d,
    int maxwidth, int keep100, int border) {
    const int rad = maxwidth / 2;
    const int keep256 = (keep100 * 256) / 100;
    const int div2rad2 = (256 * 256) / (2 * rad + 2);
    const int reach = rad + border + 1;     // distance of the reference pixels
    const int start = reach + 1, end = row_size - reach - 1;
    const Vec good = V::set1(SD_GOOD);

    for (int h = 0; h < height; h++) {
        for (int x = find_value(d, start, end, good); x < end; x = find_value(d, x + 1, end, good)) {
            const int left = x;
            while (x < end && d[x + 1] == SD_GOOD)
                x++;
            if (x >= end)
                break;          // reaches into the margin
            if (left == start && d[left - 1] == SD_GOOD)
                continue;       // started in the margin
            const int rowc = (left + x) / 2;
            const BYTE *VS_RESTRICT s = src_data + rowc;
            const BYTE *VS_RESTRICT b = blured_data + rowc;
            BYTE *VS_RESTRICT out = dest_data + rowc;
            const int left_b = b[-reach], right_b = b[reach];
            const int left_s = (256 - keep256) * s[-reach], right_s = (256 - keep256) * s[reach];

            for (int i = -rad; i <= rad; i++) {
                int detail = s[i] - b[i];
                int newdata1 = (keep256 * (detail + left_b) + left_s) / 256;
                int newdata2 = (keep256 * (detail + right_b) + right_s) / 256;
                out[i] = static_cast<BYTE>(clamp_u8(((newdata1 * (rad - i + 1) + newdata2 * (rad + i + 1)) * div2rad2) / (256 * 256)));
            }
            for (int i = -rad - border; i < -rad; i++)
                out[i] = static_cast<BYTE>(clamp_u8((keep256 * (s[i] - b[i] + left_b) + left_s) / 256));
            for (int i = rad + 1; i <= rad + border; i++)
                out[i] = static_cast<BYTE>(clamp_u8((keep256 * (s[i] - b[i] + right_b) + right_s) / 256));
        }
        src_data += src_pitch;
        dest_data += dest_pitch;
        blured_data += blured_pitch;
        d += row_size;
    }
}

} // namespace

#define DESCRATCH_KERNEL_TABLE(variable, name) \
    extern const DeScratchKernels variable; \
    constexpr DeScratchKernels variable = { name, get_extrems, remove_min_extrems, close_gaps, test_scratches, mark_scratches, remove_scratches };
