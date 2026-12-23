// =====================================================================================================================
//  Binocular - tests/ebucheck.cpp
//
//  Checks the loudness meter against the EBU's synthetic test cases, at 44.1, 48 and 96 kHz:
//    - EBU Tech 3341 cases 1-6: integrated, momentary and short-term loudness (case 6 in 5.0)
//    - the momentary and short-term maxima
//    - EBU Tech 3342 cases 1-4: loudness range
//    - true peak: a sweep of sines with random phase, and phase-locked sines (the hardest case for oversampling)
//    - 7.1 (2026-12-16, with the 7.1 support): the channel weights (sides +1.5 dB, rears 0 dB after BS.1770-4/-5
//      table 4), true peak in a rear channel, the 7.1 -> 5.1 -> Lo / Ro downmix and the vectorscope directions
//  Cases 7 and 8 need the EBU's own recordings and are not part of it. Exits with 1 if anything fails.
//  The GitHub build runs it before anything is released (2026-12-16; before, it was only run by hand).
//
//  Build and run, from the repository root (needs the JUCE folder next to it, as the plug-in does):
//    cmake -S . -B build -DBN_MEASURE_TEST=ON && cmake --build build --config Release --target BinocularEbuCheck
//    build/BinocularEbuCheck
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
// nch: 2 (stereo), 6 (5.1) or 8 (7.1); 'surround' true means 5.1 unless nch says 8
static Res run(double sr, const std::vector<Seg>& segs, bool surround,
               std::function<void(double t, double* ch)> custom = nullptr, double total = 0, int nchWanted = 0,
               bn::Analyzer* keep = nullptr) {
    bn::Settings st;
    st.measure = 0;
    st.surround = surround || nchWanted >= 6;
    st.sevenOne = nchWanted == 8;
    st.pair = 2;
    st.dmxCentre = st.dmxSurround = 0.7071;
    st.dmxLfe = 0;
    bn::Analyzer own;
    bn::Analyzer& a = keep ? *keep : own;
    a.prepare(sr, st);
    bn::Transport tr;
    tr.playing = true;
    const int nch = st.sevenOne ? 8 : st.surround ? 6 : 2, bs = 480;
    std::vector<std::vector<float>> buf(nch, std::vector<float>(bs));
    double len = total;
    if (!custom) {
        len = 0;
        for (auto& s : segs)
            len += s.secs;
    }
    const long N = (long)std::llround(len * sr);
    double ch[8];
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
                for (int k = 0; k < 8; k++)
                    ch[k] = v;
                if (surround) {
                    ch[3] = 0;
                }
            }
            for (int k = 0; k < nch; k++)
                buf[k][i] = (float)ch[k];
        }
        const float* ptr[8];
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

        // ---- 7.1 (2026-12-16). Channels: L R C LFE Lss Rss Lrs Rrs.
        // 3341-6 with the surrounds at the sides: the sides weigh +1.5 dB like 5.1's surrounds, so the same -23
        r = run(
            sr, {}, true,
            [](double t, double* c) {
                const double s = std::sin(2 * M_PI * 1000 * t);
                for (int k = 0; k < 8; k++)
                    c[k] = 0;
                c[0] = c[1] = std::pow(10, -28.0 / 20) * s;
                c[2] = std::pow(10, -24.0 / 20) * s;
                c[4] = c[5] = std::pow(10, -30.0 / 20) * s;
            },
            20, 8);
        check("7.1: 3341-6 with the sides (+1.5 dB)", r.I, -23, .1, .1);
        // the same with the surrounds at the rears: they weigh 0 dB, so they must be 1.49 dB louder for the same -23
        r = run(
            sr, {}, true,
            [](double t, double* c) {
                const double s = std::sin(2 * M_PI * 1000 * t);
                for (int k = 0; k < 8; k++)
                    c[k] = 0;
                c[0] = c[1] = std::pow(10, -28.0 / 20) * s;
                c[2] = std::pow(10, -24.0 / 20) * s;
                c[6] = c[7] = std::pow(10, (-30.0 + 10 * std::log10(1.41)) / 20) * s;
            },
            20, 8);
        check("7.1: 3341-6 with the rears (0 dB)", r.I, -23, .1, .1);
        // the LFE never counts, in 7.1 neither: a 60 Hz LFE at -6 dBFS next to the centre changes nothing
        r = run(
            sr, {}, true,
            [](double t, double* c) {
                for (int k = 0; k < 8; k++)
                    c[k] = 0;
                c[2] = std::pow(10, -23.0 / 20) * std::sin(2 * M_PI * 1000 * t);
                c[3] = 0.5 * std::sin(2 * M_PI * 60 * t);
            },
            20, 8);
        // (a sine in one channel only: -23 dBFS reads -26 LUFS; the EBU cases put it in two channels for -23)
        check("7.1: C alone -23 dBFS, loud LFE (LUFS)", r.I, -26, .1, .1);
        // true peak in a rear channel alone (fs/4, 45 degrees: the samples miss the top by 3 dB)
        r = run(
            sr, {}, true,
            [&](double t, double* c) {
                for (int k = 0; k < 8; k++)
                    c[k] = 0;
                const double fade = t < 0.05 ? 0.5 - 0.5 * std::cos(M_PI * t / 0.05) : 1;
                c[7] = fade * 0.5 * std::sin(2 * M_PI * sr / 4 * t + M_PI / 4);
            },
            1, 8);
        check("7.1: TP in Rrs alone (amplitude -6.02)", r.TP, -6.02, .4, .2);
        // the downmix: 7.1 folds to 5.1 (Ls = 0.707 Lss + 0.707 Lrs), then Lo = L + 0.707 C + 0.707 Ls.
        // A sine in Lss alone reaches Lo at 0.5 = -6.02 dB, in 5.1 a sine in Ls at 0.707 = -3.01 dB.
        {
            bn::Analyzer a71, a51;
            auto one = [](int chan) {
                return [chan](double t, double* c) {
                    for (int k = 0; k < 8; k++)
                        c[k] = 0;
                    c[chan] = std::sin(2 * M_PI * 1000 * t);
                };
            };
            run(sr, {}, true, one(4), 2, 8, &a71);
            run(sr, {}, true, one(4), 2, 6, &a51);
            // levelL: power of Lo in dB; a full-scale sine has a power of 0.5 = -3.01 dB
            check("7.1 downmix: Lss into Lo (dB)", a71.levelL + 3.0103, -6.02, .1, .1);
            check("5.1 downmix: Ls into Lo (dB)", a51.levelL + 3.0103, -3.01, .1, .1);
            check("7.1 downmix: Lss not in Ro (dB, under -100)", a71.levelR, -200, 100, 100);
            // a sine in Lrs and Rrs alike: Lo = Ro, the correlation +1
            bn::Analyzer ar;
            run(
                sr, {}, true,
                [](double t, double* c) {
                    for (int k = 0; k < 8; k++)
                        c[k] = 0;
                    c[6] = c[7] = std::sin(2 * M_PI * 1000 * t);
                },
                2, 8, &ar);
            check("7.1 downmix: Lrs = Rrs gives correlation +1", ar.total, 1, .01, .01);
        }
        // the vectorscope: one speaker alone points at its angle (Lss -90, Lrs -135, Rrs +135 degrees)
        for (int chan : {4, 6, 7}) {
            bn::Analyzer av;
            run(
                sr, {}, true,
                [chan](double t, double* c) {
                    for (int k = 0; k < 8; k++)
                        c[k] = 0;
                    c[chan] = 0.5 * std::sin(2 * M_PI * 1000 * t);
                },
                0.5, 8, &av);
            const int w = (av.vecWrite.load() - 1 + bn::Analyzer::kVecSize) & (bn::Analyzer::kVecSize - 1);
            const double deg = std::atan2(av.vecX[(size_t)w], av.vecY[(size_t)w]) * 180 / M_PI;
            const double want = chan == 4 ? -90 : chan == 6 ? -135 : 135;
            char name[64];
            std::snprintf(name, sizeof name, "7.1 vectorscope: %s alone (degrees)",
                          chan == 4   ? "Lss"
                          : chan == 6 ? "Lrs"
                                      : "Rrs");
            check(name, deg, want, 1, 1);
        }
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

    // A broken sample from another plug-in ("not a number") must not end the program, and the meter reads right
    // again by itself (2026-12-23: before, such a sample made the loudness histogram write outside its memory, and
    // every reading stayed empty until a reset).
    {
        bn::Analyzer a;
        run(48000, {}, false, [](double, double* c) { c[0] = c[1] = std::nan(""); }, 1, 0, &a);
        check("broken samples are noticed", a.brokenSamples, 1, 0, 0);
        bn::Settings st;
        st.measure = 0;
        // 20 s in all: the few blocks half silence, half tone at the start must not weigh in the integrated value
        std::vector<float> tone(48000 * 10);
        for (size_t i = 0; i < tone.size(); i++)
            tone[i] = (float)(std::pow(10, -23.0 / 20) * std::sin(2 * M_PI * 1000 * (double)i / 48000));
        const float* ch[2] = {tone.data(), tone.data()};
        for (int block = 0; block < 2; block++)  // the integrated value follows one block later
            a.process(ch, (int)tone.size(), st, {});
        check("after broken samples: I (-23 dBFS)", a.integrated, -23, .1, .1);
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
