// Compares every instruction set the CPU supports with the C code, stage by stage, on random and scratched pictures.
#include "../src/kernels.h"
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

static std::mt19937 rng(1);

static int rnd(int lo, int hi) {
    return lo + static_cast<int>(rng() % static_cast<unsigned>(hi - lo + 1));
}

// smooth background, noise and slightly inclined scratches; every eighth picture is pure noise
static void fill(std::vector<BYTE> &v, int pitch, int w, int h, int kind) {
    const int noise = kind == 0 ? 255 : rnd(0, 12);
    const int base = rnd(0, 255), step = rnd(-2, 2);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int p = base + x * step / 4 + rnd(-noise, noise);
            v[y * pitch + x] = static_cast<BYTE>(p < 0 ? 0 : (p > 255 ? 255 : p));
        }
    for (int n = kind == 0 ? 0 : w / 8; n > 0; n--) {
        const int x0 = rnd(0, w - 1), y0 = rnd(0, h - 1), y1 = rnd(y0, h - 1), width = rnd(1, 15), depth = rnd(-60, 60), slope = rnd(-10, 10);
        for (int y = y0; y <= y1; y++) {
            if (rnd(0, 9) == 0)
                continue;
            for (int i = 0; i < width; i++) {
                const int x = x0 + i + (y - y0) * slope / 100;
                if (x < 0 || x >= w)
                    continue;
                const int p = v[y * pitch + x] + depth;
                v[y * pitch + x] = static_cast<BYTE>(p < 0 ? 0 : (p > 255 ? 255 : p));
            }
        }
    }
}

int main() {
    const DeScratchKernels *c;
    select_kernels(0, &c);
    int failures = 0;
    for (int opt = 1; opt <= 4; opt++) {
        const DeScratchKernels *k;
        if (select_kernels(opt, &k)) {
            printf("opt=%d: not supported here\n", opt);
            continue;
        }
        rng.seed(1);
        int bad = 0;
        long long good = 0, extrema = 0;
        for (int i = 0; i < 4000; i++) {
            const int maxwidth = 1 + 2 * rnd(0, 7), border = rnd(0, 5);
            const int w = rnd(maxwidth + 3, i % 4 ? 90 : 300), h = rnd(1, 70);
            const int src_pitch = w + rnd(0, 9), blur_pitch = w + rnd(0, 9), dest_pitch = w + rnd(0, 9);
            // exactly as large as documented, so that address sanitizers see any excess read
            std::vector<BYTE> src(src_pitch * h), blur(blur_pitch * h);
            fill(blur, blur_pitch, w, h, i % 8);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    src[y * src_pitch + x] = static_cast<BYTE>(blur[y * blur_pitch + x] + rnd(0, 3));
            const int mindif = (i & 1 ? 1 : -1) * (i % 16 == 1 ? rnd(200, 1000) : rnd(1, 20));
            const int asym = i % 16 == 2 ? rnd(200, 1000) : rnd(0, 60);
            const int minwidth = 1 + 2 * rnd(0, maxwidth / 2), maxgap = i % 5 ? rnd(0, 6) : rnd(0, 255);
            const int minlen = rnd(1, 30), maxlen = rnd(20, 100), keep = rnd(0, 100);
            const float maxangle = static_cast<float>(rnd(0, 900)) / 10;

            std::vector<BYTE> d[2], out[2], mark[2];
            const DeScratchKernels *kk[2] = { c, k };
            const char *stage = nullptr;
            for (int t = 0; t < 2; t++) {
                d[t].assign(w * h + SCRATCHDATA_PADDING, SD_EXTREM);
                out[t].assign(dest_pitch * h, 77);
                mark[t].assign(dest_pitch * h, 77);
            }
            auto same = [&](const char *name) {
                if (!stage && memcmp(d[0].data(), d[1].data(), d[0].size()))
                    stage = name;
            };
            for (int t = 0; t < 2; t++)
                kk[t]->get_extrems(blur.data(), blur_pitch, w, h, d[t].data(), mindif, asym, maxwidth);
            same("get_extrems");
            for (int n = 0; n < w * h; n++)
                extrema += d[0][n] == SD_EXTREM;
            if (minwidth > 1) {
                for (int t = 0; t < 2; t++)
                    kk[t]->remove_min_extrems(blur.data(), blur_pitch, w, h, d[t].data(), mindif, asym, minwidth - 2);
                same("remove_min_extrems");
            }
            for (int t = 0; t < 2; t++)
                kk[t]->close_gaps(d[t].data(), w, h, maxgap);
            same("close_gaps");
            for (int t = 0; t < 2; t++)
                kk[t]->test_scratches(d[t].data(), w, h, maxwidth, minlen, maxlen, maxangle);
            same("test_scratches");
            for (int n = 0; n < w * h; n++)
                good += d[0][n] == SD_GOOD;
            for (int t = 0; t < 2; t++) {
                kk[t]->mark_scratches(mark[t].data(), dest_pitch, w, h, d[t].data(), SD_GOOD, 255);
                kk[t]->mark_scratches(mark[t].data(), dest_pitch, w, h, d[t].data(), SD_REJECT, 127);
                kk[t]->remove_scratches(src.data(), src_pitch, out[t].data(), dest_pitch, blur.data(), blur_pitch, w, h, d[t].data(), maxwidth, keep, border);
            }
            if (!stage && mark[0] != mark[1])
                stage = "mark_scratches";
            if (!stage && out[0] != out[1])
                stage = "remove_scratches";
            if (stage && ++bad <= 5)
                printf("opt=%d (%s): %s differs, picture %d (%dx%d)\n", opt, k->name, stage, i, w, h);
        }
        printf("opt=%d (%s): %s (%lld extrema, %lld scratch points)\n", opt, k->name, bad ? "DIFFERS" : "identical to C", extrema, good);
        failures += bad;
    }
    return failures ? 1 : 0;
}
