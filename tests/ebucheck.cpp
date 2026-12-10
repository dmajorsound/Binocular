// =====================================================================================================================
//  Binocular - tests/ebucheck.cpp
//
//  Checks the loudness meter against the EBU's synthetic test cases, at 44.1, 48 and 96 kHz:
//    - EBU Tech 3341 cases 1-6: integrated, momentary and short-term loudness (case 6 in 5.0)
//    - the momentary and short-term maxima
//    - EBU Tech 3342 cases 1-4: loudness range
//    - true peak: a sweep of sines with random phase, and phase-locked sines (the hardest case for oversampling)
//  Cases 7 and 8 need the EBU's own recordings and are not part of it. Exits with 1 if anything fails.
//
//  Build and run, from the repository root:
//    c++ -O2 -std=c++17 -DWDL_FFT_REALSIZE=8 -Isrc -Ithird_party/wdl \
//        tests/ebucheck.cpp src/Analyzer.cpp third_party/wdl/fft.c -o ebucheck && ./ebucheck
// =====================================================================================================================

#include "Analyzer.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include <random>
#include <functional>

// a piece of the test signal: a 1 kHz sine at a level, for a time
struct Seg {
    double secs, dbfs;
};

// what the analyzer measured
struct Res {
    double I, M, S, LRA, TP, Mmax, Smax;
};

// Feeds a signal through a fresh analyzer and returns its readings. Either a list of 1 kHz segments (in both channels,
// or in all five main channels for surround), or a custom generator that fills one sample of every channel.
static Res run(double sr, const std::vector<Seg>& segs, bool surround,
               std::function<void(double t, double* ch)> custom = nullptr, double total = 0) {
    bn::Settings st;
    st.measure = 0;
    st.surround = surround;
    st.pair = 2;
    st.dmxCentre = st.dmxSurround = 0.7071;
    st.dmxLfe = 0;
    bn::Analyzer a;
    a.prepare(sr, st);
    bn::Transport tr;
    tr.playing = true;
    const int nch = surround ? 6 : 2, bs = 480;
    std::vector<std::vector<float>> buf(nch, std::vector<float>(bs));
    double len = total;
    if (!custom) {
        len = 0;
        for (auto& s : segs)
            len += s.secs;
    }
    const long N = (long)std::llround(len * sr);
    double ch[6];
    for (long p = 0; p < N; p += bs) {
        const int n = (int)std::min<long>(bs, N - p);
        for (int i = 0; i < n; i++) {
            const double t = (p + i) / sr;
            if (custom)
                custom(t, ch);
            else {
                double acc = 0, db = -200;
                for (auto& s : segs) {
                    if (t < acc + s.secs) {
                        db = s.dbfs;
                        break;
                    }
                    acc += s.secs;
                }
                const double v = std::pow(10, db / 20) * std::sin(2 * M_PI * 1000 * t);
                for (int k = 0; k < 6; k++)
                    ch[k] = v;
                if (surround) {
                    ch[3] = 0;
                }
            }
            for (int k = 0; k < nch; k++)
                buf[k][i] = (float)ch[k];
        }
        const float* ptr[6];
        for (int k = 0; k < nch; k++)
            ptr[k] = buf[k].data();
        a.process(ptr, n, st, tr);
    }
    return {
        a.integrated,   a.momentary,   a.shortTerm, a.range, a.truePeakMax > 0 ? 20 * std::log10(a.truePeakMax) : -999,
        a.momentaryMax, a.shortTermMax};
}

// how many checks failed
static int fails = 0;

// one check: prints the value and whether it lies within want - tolLo .. want + tolHi
static void check(const char* name, double got, double want, double tolLo, double tolHi) {
    const bool ok = got >= want - tolLo && got <= want + tolHi;
    if (!ok)
        fails++;
    printf("  %-44s %8.2f  (want %.1f %+.1f/%+.1f) %s\n", name, got, want, tolHi, -tolLo, ok ? "ok" : "FAIL");
}

// every case at every sample rate
int main() {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        printf("== %.1f kHz\n", sr / 1000);
        Res r;
        r = run(sr, {{20, -23}}, false);
        check("3341-1 I (-23 dBFS)", r.I, -23, .1, .1);
        check("3341-1 M", r.M, -23, .1, .1);
        check("3341-1 S", r.S, -23, .1, .1);
        r = run(sr, {{20, -33}}, false);
        check("3341-2 I (-33 dBFS)", r.I, -33, .1, .1);
        r = run(sr, {{10, -36}, {60, -23}, {10, -36}}, false);
        check("3341-3 I", r.I, -23, .1, .1);
        r = run(sr, {{10, -72}, {10, -36}, {60, -23}, {10, -36}, {10, -72}}, false);
        check("3341-4 I", r.I, -23, .1, .1);
        r = run(sr, {{20, -26}, {20.1, -20}, {20, -26}}, false);
        check("3341-5 I", r.I, -23, .1, .1);
        // 3341-6: 5.0, L R at -28 dBFS, C at -24 dBFS, Ls Rs at -30 dBFS
        r = run(
            sr, {}, true,
            [](double t, double* c) {
                const double s = std::sin(2 * M_PI * 1000 * t);
                c[0] = c[1] = std::pow(10, -28.0 / 20) * s;
                c[2] = std::pow(10, -24.0 / 20) * s;
                c[3] = 0;
                c[4] = c[5] = std::pow(10, -30.0 / 20) * s;
            },
            20);
        check("3341-6 I (5.0)", r.I, -23, .1, .1);
        // momentary / short-term max: 1 kHz -20 dBFS bursts (as in 3341 cases 9-12, simplified): one 3 s burst in -60
        // dBFS
        r = run(sr, {{5, -60}, {3, -20}, {5, -60}}, false);
        check("Short-term max (3 s burst -20)", r.Smax, -20, .1, .1);
        check("Momentary max", r.Mmax, -20, .1, .1);
        // 3342 loudness range
        r = run(sr, {{20, -20}, {20, -30}}, false);
        check("3342-1 LRA", r.LRA, 10, 1, 1);
        r = run(sr, {{20, -20}, {20, -15}}, false);
        check("3342-2 LRA", r.LRA, 5, 1, 1);
        r = run(sr, {{20, -40}, {20, -20}}, false);
        check("3342-3 LRA", r.LRA, 20, 1, 1);
        r = run(sr, {{20, -50}, {20, -35}, {20, -20}, {20, -35}, {20, -50}}, false);
        check("3342-4 LRA", r.LRA, 15, 1, 1);
        // true peak: sines at -6 dBFS amplitude from 1 kHz up to 0.45 fs, random phase; true peak is -6 dBTP.
        // EBU Tech 3341 tolerance for true peak: +0.2 / -0.4 dB
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> ph(0, 2 * M_PI);
        double worstLo = 0, worstHi = 0, worstF = 0;
        for (double f = 1000; f < 0.45 * sr; f *= 1.07) {
            const double phase = ph(rng);
            const double amp = std::pow(10, -6.0 / 20);
            r = run(
                sr, {}, false,
                [&](double t, double* c) {
                    const double fade = t < 0.05 ? 0.5 - 0.5 * std::cos(M_PI * t / 0.05) : 1;
                    c[0] = c[1] = fade * amp * std::sin(2 * M_PI * f * t + phase);
                },
                0.5);  // faded in: a hard start overshoots in any oversampler
            const double e = r.TP + 6;
            if (e < worstLo) {
                worstLo = e;
                worstF = f;
            }
            if (e > worstHi)
                worstHi = e;
        }
        // the hard cases: phase-locked sines (the same points every period), 16 phases each
        double lockLo = 0, lockHi = 0, lockF = 0;
        for (double frac : {1.0 / 8, 1.0 / 6, 1.0 / 5, 1.0 / 4, 1.0 / 3, 0.4, 0.45}) {
            for (int k = 0; k < 16; k++) {
                const double f = frac * sr, phase = k * 2 * M_PI / 16 / (1 / frac);
                const double amp = std::pow(10, -6.0 / 20);
                r = run(
                    sr, {}, false,
                    [&](double t, double* c) {
                        const double fade = t < 0.05 ? 0.5 - 0.5 * std::cos(M_PI * t / 0.05) : 1;
                        c[0] = c[1] = fade * amp * std::sin(2 * M_PI * f * t + phase);
                    },
                    0.2);
                const double e = r.TP + 6;
                if (e < lockLo) {
                    lockLo = e;
                    lockF = f;
                }
                if (e > lockHi)
                    lockHi = e;
            }
        }
        printf("  true peak, phase-locked sines up to 0.45 fs: error %+.2f / %+.2f dB (worst at %.0f Hz)\n", lockHi,
               lockLo, lockF);
        if (lockHi > 0.2 || lockLo < -0.4) {
            fails++;
            printf("  phase-locked FAIL\n");
        }
        printf("  true peak sweep 1 kHz-%.1f kHz: error %+.2f / %+.2f dB (worst low at %.0f Hz)\n", 0.45 * sr / 1000,
               worstHi, worstLo, worstF);
        if (worstHi > 0.2 || worstLo < -0.4) {
            fails++;
            printf("  true peak sweep FAIL\n");
        }
        // 3341 TP cases with the classic inter-sample peaks: fs/4 sine, 45 deg phase, samples at 0.707 -> 0 dBTP (at -6
        // dBFS amplitude here)
        r = run(
            sr, {}, false,
            [&](double t, double* c) {
                const double fade = t < 0.05 ? 0.5 - 0.5 * std::cos(M_PI * t / 0.05) : 1;
                c[0] = c[1] = fade * 0.5 * std::sin(2 * M_PI * sr / 4 * t + M_PI / 4);
            },
            1);
        check("TP fs/4 45 deg (amplitude -6.02)", r.TP, -6.02, .4, .2);
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
