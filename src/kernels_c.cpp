// Portable reference code; every other instruction set gives the same result.
#include "kernels.h"
#include <algorithm>
#include <cassert>
#include <cstdlib>

template<int maxwidth>
static void  get_extrems_plane(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym) {
    constexpr int mw0 = (maxwidth + 1) / 2; // 7
    constexpr int mwp1 = mw0 + 1; // 8
    constexpr int mwm1 = mw0 - 1; // 6

    if (mindif > 0) { // black (low value) scratches

        for (int h = 0; h < height; h += 1) {
            for (int row = 0; row < mwp1; row += 1)
                d[row] = SD_NULL;
            for (int row = mwp1; row < row_size - mwp1; row += 1) {    // middle rows
                if ((s[row - mw0] - s[row] > mindif) && (s[row + mw0] - s[row] > mindif)
                    && (abs(s[row - mwp1] - s[row + mwp1]) <= asym)
                    && (s[row - mw0] - s[row - mwm1] + s[row + mw0] - s[row + mwm1] > s[row - mwp1] - s[row - mw0] + s[row + mwp1] - s[row + mw0]))
                    d[row] = SD_EXTREM;  // sharp extremum found
                else
                    d[row] = SD_NULL;
            }
            for (int row = row_size - mwp1; row < row_size; row += 1)
                d[row] = SD_NULL;

            s += src_pitch;
            d += row_size;
        }

    } else {    // white (high value) scratches

        for (int h = 0; h < height; h += 1) {
            for (int row = 0; row < mwp1; row += 1)
                d[row] = SD_NULL;
            for (int row = mwp1; row < row_size - mwp1; row += 1) {    // middle rows
                if ((s[row - mw0] - s[row] < mindif) && (s[row + mw0] - s[row] < mindif)
                    && (abs(s[row - mwp1] - s[row + mwp1]) <= asym)
                    && (s[row - mw0] - s[row - mwm1] + s[row + mw0] - s[row + mwm1] < s[row - mwp1] - s[row - mw0] + s[row + mwp1] - s[row + mw0]))
                    d[row] = SD_EXTREM;    // sharp extremum found
                else
                    d[row] = SD_NULL;
            }
            for (int row = row_size - mwp1; row < row_size; row += 1)
                d[row] = SD_NULL;

            s += src_pitch;
            d += row_size;
        }
    }
}

// removewidth = minwidth - 2;
template<int removewidth>
static void  remove_min_extrems_plane(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym) {
    constexpr int rw0 = (removewidth + 1) / 2;
    constexpr int rwp1 = rw0 + 1;
    constexpr int rwm1 = rw0 - 1;

    if (mindif > 0) { // black (low value) scratches

        for (int h = 0; h < height; h += 1) {
            for (int row = rwp1; row < row_size - rwp1; row += 1) {
                if (d[row] == SD_EXTREM && (s[row - rw0] - s[row] > mindif) && (s[row + rw0] - s[row] > mindif)
                    && (abs(s[row - rwp1] - s[row + rwp1]) <= asym)
                    && (s[row - rw0] - s[row - rwm1] + s[row + rw0] - s[row + rwm1] > s[row - rwp1] - s[row - rw0] + s[row + rwp1] - s[row + rw0]))
                    d[row] = SD_NULL;
            }

            s += src_pitch;
            d += row_size;
        }

    } else {    // white (high value) scratches

        for (int h = 0; h < height; h += 1) {
            for (int row = rwp1; row < row_size - rwp1; row += 1) {
                if (d[row] == SD_EXTREM && (s[row - rw0] - s[row] < mindif) && (s[row + rw0] - s[row] < mindif)
                    && (abs(s[row - rwp1] - s[row + rwp1]) <= asym)
                    && (s[row - rw0] - s[row - rwm1] + s[row + rw0] - s[row + rwm1] < s[row - rwp1] - s[row - rw0] + s[row + rwp1] - s[row + rw0]))
                    d[row] = SD_NULL;
            }

            s += src_pitch;
            d += row_size;
        }
    }
}

static void  close_gaps(BYTE *VS_RESTRICT d, int rows, int height, int maxgap) {
    for (int h = maxgap; h < height; h++) {
        for (int r = 0; r < rows; r++) {
            int rh = r + h * rows;
            if (d[rh] == SD_EXTREM) {       // found first point of candidate
                for (int j = 1; j < maxgap; j++)
                    d[rh - j * rows] = SD_EXTREM;    // expand to previous lines in range
            }
        }
    }
}

// fixme, weird variable scoping but probably not worth the effort to improve further
static void  test_scratches(BYTE *VS_RESTRICT d, int rows, int height, int maxwidth, int minlens, int maxlens, float maxangle) {
    int rhcnew = 0;
    int len = 0;
    BYTE maskold, masknew;

    for (int h = 0; h < height; h += 1) {
        for (int r = 2; r < rows - 2; r += 1) {
            int rh = r + h * rows;
            if (d[rh] == SD_EXTREM) {       // found first point of candidate

                for (int pass = 1; pass <= 2; pass += 1) {	// two passes

                    if (pass == 1) {             // First pass - test
                        maskold = SD_EXTREM;
                        masknew = SD_TESTED;
                    } else {                      // Second pass - decision
                        maskold = SD_TESTED;  // repeat last cycle, but convert SD_TESTED to masknew
                        if (len >= minlens && len <= maxlens) {
                            masknew = SD_GOOD;
                        }  // Good scratch found!
                        else {
                            masknew = SD_REJECT;
                        }   // Bad scratch, reject
                    }

                    int rhc = rh + 1;             // centered to scratch for maxwidth=3

                    for (len = 0; len < height - h; len += 1) {     // cycle along scratch
                        int nrow = 0;  // number good points in row
                        if (maxwidth >= 3) {
                            if (d[rhc - 2] == maskold) {
                                d[rhc - 2] = masknew;
                                rhcnew = rhc - 2;
                                nrow = nrow + 1;
                            }
                            if (d[rhc + 2] == maskold) {
                                d[rhc + 2] = masknew;
                                rhcnew = rhc + 2;
                                nrow = nrow + 1;
                            }
                        }
                        if (d[rhc - 1] == maskold) {
                            d[rhc - 1] = masknew;
                            rhcnew = rhc - 1;
                            nrow = nrow + 1;
                        }
                        if (d[rhc + 1] == maskold) {
                            d[rhc + 1] = masknew;
                            rhcnew = rhc + 1;
                            nrow = nrow + 1;
                        }
                        if (d[rhc] == maskold) {
                            d[rhc] = masknew;
                            rhcnew = rhc;
                            nrow = nrow + 1;
                        }
                        // end of points tests, check result for row:
                        if ((nrow > 0) && (maxwidth + len * maxangle / 57 > abs(rhcnew % rows - r)))// check gap, and angle
                        {
                            rhc = rhcnew + rows;           // new center for next row test
                        } else {    // if no points or big angle, it is end of scratch, break  cycle
                            break;
                        }
                    }
                }
            }
        }
    }
}

static void  mark_scratches_plane(BYTE *VS_RESTRICT dest_data, ptrdiff_t dest_pitch, ptrdiff_t row_size, int height, BYTE *VS_RESTRICT scratchdata, BYTE mask, BYTE value) {
    for (int h = 0; h < height; h++) {
        for (int row = 0; row < row_size; row++) {
            if (scratchdata[row] == mask)
                dest_data[row] = value;
        }
        dest_data += dest_pitch;
        scratchdata += row_size;
    }
}

static void remove_scratches_plane(const BYTE *VS_RESTRICT src_data, ptrdiff_t src_pitch, BYTE *VS_RESTRICT dest_data, ptrdiff_t dest_pitch,
    const BYTE *VS_RESTRICT blured_data, ptrdiff_t blured_pitch, int row_size, int height, BYTE *VS_RESTRICT d,
    int maxwidth, int keep100, int border) {
    int rad = maxwidth / 2;  // 3/2=1
    int keep256 = (keep100 * 256) / 100; // to norm 256
    int div2rad2 = (256 * 256) / (2 * rad + 2); // to div by 2*rad+2, replace division by mult and shift

    for (int h = 0; h < height; h += 1) {
        int left = 0; // v.0.9.1
        for (int row = rad + border + 2; row < row_size - rad - border - 2; row += 1) {

            if (!!(d[row] & SD_GOOD) && !(d[row - 1] & SD_GOOD))         // the scratch left
                left = row;                                           // memo
            if (left != 0 && !!(d[row] & SD_GOOD) && !(d[row + 1] & SD_GOOD)) {        // the scratch right
                int rowc = (left + row) / 2;                                // the scratch center

                for (int i = -rad; i <= rad; i += 1) {          // in scratch
                    int newdata1 = ((keep256 * (src_data[rowc + i] + blured_data[rowc - rad - border - 1] - blured_data[rowc + i])) + (256 - keep256) * src_data[rowc - rad - border - 1]) / 256;
                    int newdata2 = ((keep256 * (src_data[rowc + i] + blured_data[rowc + rad + border + 1] - blured_data[rowc + i])) + (256 - keep256) * src_data[rowc + rad + border + 1]) / 256;
                    int newdata = ((newdata1 * (rad - i + 1) + newdata2 * (rad + i + 1)) * div2rad2) / (256 * 256); // weighted left and right
                    dest_data[rowc + i] = std::min(255, std::max(0, newdata));
                }
                for (int i = -rad - border; i < -rad; i += 1) {         // at left border
                    int newdata = src_data[rowc + i] + blured_data[rowc - rad - border - 1] - blured_data[rowc + i];
                    newdata = (keep256 * newdata + (256 - keep256) * src_data[rowc - rad - border - 1]) / 256;
                    dest_data[rowc + i] = std::min(255, std::max(0, newdata));
                }
                for (int i = rad + 1; i <= rad + border; i += 1) {         // at right border
                    int newdata = src_data[rowc + i] + blured_data[rowc + rad + border + 1] - blured_data[rowc + i];
                    newdata = (keep256 * newdata + (256 - keep256) * src_data[rowc + rad + border + 1]) / 256;
                    dest_data[rowc + i] = std::min(255, std::max(0, newdata));
                }
                left = 0;
            }
        }
        src_data += src_pitch;
        dest_data += dest_pitch;
        blured_data += blured_pitch;
        d += row_size;
    }

}

static void get_extrems_c(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int maxwidth) {
    switch (maxwidth) {
    case 1: get_extrems_plane<1>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 3: get_extrems_plane<3>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 5: get_extrems_plane<5>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 7: get_extrems_plane<7>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 9: get_extrems_plane<9>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 11: get_extrems_plane<11>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 13: get_extrems_plane<13>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 15: get_extrems_plane<15>(s, src_pitch, row_size, height, d, mindif, asym); break;
    default:
        assert(false);
    }
}

static void remove_min_extrems_c(const BYTE *VS_RESTRICT s, ptrdiff_t src_pitch, int row_size, int height, BYTE *VS_RESTRICT d, int mindif, int asym, int removewidth) {
    switch (removewidth) {
    case 1: remove_min_extrems_plane<1>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 3: remove_min_extrems_plane<3>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 5: remove_min_extrems_plane<5>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 7: remove_min_extrems_plane<7>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 9: remove_min_extrems_plane<9>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 11: remove_min_extrems_plane<11>(s, src_pitch, row_size, height, d, mindif, asym); break;
    case 13: remove_min_extrems_plane<13>(s, src_pitch, row_size, height, d, mindif, asym); break;
    default:
        assert(false);
    }
}

extern const DeScratchKernels kernels_c = { "C", get_extrems_c, remove_min_extrems_c, close_gaps, test_scratches, mark_scratches_plane, remove_scratches_plane };
