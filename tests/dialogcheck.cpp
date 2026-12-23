// =====================================================================================================================
//  Binocular - tests/dialogcheck.cpp
//
//  A test bench for the dialog detector (the "Dialog" reading on the loudness page), with made-up material.
//
//  Why this exists (2026-12-16, Bernd's wish "validate the dialog detector"): the detector was tuned by ear and had no
//  test at all. Real film mixes could not be used here (none at hand, and they could not go into a public repository),
//  so this bench makes its own material: synthetic speech (a voice source with gliding pitch, changing vowels,
//  syllables, consonants and pauses), music of several kinds, noise and ambience, and mixes of them. Rejected: recorded
//  speech from a free corpus - it would add megabytes of audio to the repository, and the licences differ; a synthetic
//  voice is small, exact and the same on every run.
//
//  What it can show: that the detector finds speech that has the features it looks for, that it leaves out what lacks
//  them (sustained music, noise), that dialog and non-dialog stretches are told apart in time, and that the dialog
//  reading lands where it should. What it cannot show: how close the detector is to Dolby Dialogue Intelligence on real
//  mixes (real voices, real music beds, effects, reverb, foreign languages, whispering, shouting). That needs real
//  mixes and a Dolby meter; docs/dialog-detector.md lists what to try.
//
//  Two kinds of cases:
//    - checks: what the detector must get right; a failure ends the program with 1 (the GitHub build stops)
//    - limits: cases where it is known to go wrong or to be borderline; printed, never failing, so the
//      numbers can be watched when the detector is changed
//
//  Build and run, from the repository root (needs the JUCE folder next to it, as the plug-in does):
//    cmake -S . -B build -DBN_MEASURE_TEST=ON && cmake --build build --config Release --target BinocularDialogCheck
//    build/BinocularDialogCheck
// =====================================================================================================================

#include "Analyzer.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

static constexpr double kPi = 3.141592653589793;

// ---------------------------------------------------------------------------------------------------------------------
//  Small signal tools
// ---------------------------------------------------------------------------------------------------------------------

// a biquad (RBJ cookbook), transposed direct form II
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void bandpass(double sr, double f, double q) {  // constant 0 dB peak gain
        const double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), a0 = 1 + al;
        b0 = al / a0;
        b1 = 0;
        b2 = -al / a0;
        a1 = -2 * std::cos(w) / a0;
        a2 = (1 - al) / a0;
    }

    void highpass(double sr, double f) {
        const double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * 0.7071), c = std::cos(w), a0 = 1 + al;
        b0 = (1 + c) / 2 / a0;
        b1 = -(1 + c) / a0;
        b2 = (1 + c) / 2 / a0;
        a1 = -2 * c / a0;
        a2 = (1 - al) / a0;
    }

    void lowpass(double sr, double f) {
        const double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * 0.7071), c = std::cos(w), a0 = 1 + al;
        b0 = (1 - c) / 2 / a0;
        b1 = (1 - c) / a0;
        b2 = (1 - c) / 2 / a0;
        a1 = -2 * c / a0;
        a2 = (1 - al) / a0;
    }

    double run(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// ---------------------------------------------------------------------------------------------------------------------
//  Synthetic speech
// ---------------------------------------------------------------------------------------------------------------------
//
// A source-filter voice, the classic model of speech:
//   - the source: a glottal pulse train (a sawtooth, softened), its pitch gliding with the intonation of a phrase
//   - the filter: three formants that move from vowel to vowel (a, e, i, o, u after Peterson & Barney)
//   - syllables of 150..300 ms with a rise and fall, sometimes a consonant (a short noise burst) in front
//   - a pause of 0.3..0.8 s after every 4..10 syllables, as between phrases
// 'pitch' sets the voice: about 110 Hz a male, 210 Hz a female voice. 'seed' makes every voice its own.
struct Voice {
    double sr, pitch;
    std::mt19937 rng;
    double phase = 0, t = 0;
    // the syllable in progress
    double sylStart = 0, sylLen = 0.2, consLen = 0, nextFormant[3]{}, formant[3]{700, 1200, 2500};
    int sylLeft = 6;
    double pauseUntil = 0;
    Biquad f[3], noiseHp;
    std::uniform_real_distribution<double> uni{0, 1};

    Voice(double sampleRate, double basePitch, unsigned seed) : sr(sampleRate), pitch(basePitch), rng(seed) {
        noiseHp.highpass(sr, 2500);
        newSyllable();
    }

    void newSyllable() {
        static const double vowels[5][3] = {
            {730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
        const int v = (int)(uni(rng) * 5) % 5;
        const double scale = pitch > 160 ? 1.17 : 1.0;  // a female voice: formants about 17 % higher
        for (int k = 0; k < 3; k++)
            nextFormant[k] = vowels[v][k] * scale;
        sylStart = t;
        sylLen = 0.15 + 0.15 * uni(rng);
        consLen = uni(rng) < 0.5 ? 0.03 + 0.04 * uni(rng) : 0;
        if (--sylLeft <= 0) {
            sylLeft = 4 + (int)(uni(rng) * 7);
            pauseUntil = t + sylLen + 0.3 + 0.5 * uni(rng);
        }
    }

    double next() {
        t += 1 / sr;
        if (t >= sylStart + sylLen && t >= pauseUntil)
            newSyllable();
        const double u = t - sylStart;
        const bool silent = u > sylLen;  // the rest of a pause
        // the formants glide to the new vowel within 40 ms (coarticulation)
        for (int k = 0; k < 3; k++) {
            formant[k] += (nextFormant[k] - formant[k]) * (1 - std::exp(-1 / (0.04 * sr)));
            f[k].bandpass(sr, formant[k], 6 + 2 * k);
        }
        // intonation: a slow fall over the phrase, plus a little rise and fall within it
        const double f0 = pitch * (1 + 0.12 * std::sin(2 * kPi * 0.6 * t) + 0.05 * std::sin(2 * kPi * 2.1 * t + 1));
        phase += f0 / sr;
        if (phase >= 1)
            phase -= 1;
        const double source = 2 * phase - 1;  // sawtooth: all harmonics, falling 6 dB per octave
        // syllable envelope: a raised cosine over the vowel, after the consonant
        double env = 0, cons = 0;
        if (!silent) {
            if (u < consLen)
                cons = 0.5 * std::sin(kPi * u / consLen);
            else
                env = std::sin(kPi * (u - consLen) / std::max(0.01, sylLen - consLen));
        }
        double y = 0;
        for (int k = 0; k < 3; k++)
            y += f[k].run(source) * (k == 0 ? 1.0 : k == 1 ? 0.6 : 0.3);
        const double noise = noiseHp.run(uni(rng) * 2 - 1);
        return y * env + noise * cons * 0.3;
    }
};

// ---------------------------------------------------------------------------------------------------------------------
//  Non-speech material
// ---------------------------------------------------------------------------------------------------------------------

// a note with harmonics (falling 6 dB per octave), as an organ or a string pad would hold it
static double tone(double f, double t, int harmonics = 12) {
    double y = 0;
    for (int h = 1; h <= harmonics && h * f < 8000; h++)
        y += std::sin(2 * kPi * h * f * t) / h;
    return y;
}

// sustained chords, a new one every 2 seconds (C, A minor, F, G)
static double chords(double t) {
    static const double c[4][3] = {
        {261.6, 329.6, 392.0}, {220.0, 261.6, 329.6}, {174.6, 220.0, 261.6}, {196.0, 246.9, 293.7}};
    const int k = (int)(t / 2) % 4;
    return (tone(c[k][0], t) + tone(c[k][1], t) + tone(c[k][2], t)) / 3;
}

// a plucked melody: a new note every 250 ms, each dying away (a guitar or piano line)
static double melody(double t) {
    static const double notes[8] = {392.0, 440.0, 493.9, 523.3, 493.9, 440.0, 392.0, 329.6};
    const double step = 0.25;
    const int k = (int)(t / step) % 8;
    const double u = std::fmod(t, step);
    return tone(notes[k], t, 8) * std::exp(-u * 10);
}

// a singer: a held vowel with vibrato (5.5 Hz, +-2 %), a new note every second
static double singing(double t, Biquad* f) {
    static const double notes[4] = {220.0, 246.9, 261.6, 196.0};
    const double f0 = notes[(int)t % 4] * (1 + 0.02 * std::sin(2 * kPi * 5.5 * t));
    static double ph = 0;  // one singer per program run; the bench runs at 48 kHz
    ph += f0 / 48000.0;
    ph -= std::floor(ph);
    const double src = 2 * ph - 1;
    return f[0].run(src) + 0.6 * f[1].run(src) + 0.3 * f[2].run(src);
}

// ---------------------------------------------------------------------------------------------------------------------
//  The run: a signal through a fresh analyzer
// ---------------------------------------------------------------------------------------------------------------------

struct Res {
    double integrated, dialog, share;
    std::vector<char> speechPerSecond;  // was dialog detected at the end of each second
};

// gen(t, ch) fills one sample of every channel (2, 6 or 8)
static Res run(double sr, int nch, double secs, const std::function<void(double, double*)>& gen) {
    bn::Settings st;
    st.measure = 0;
    st.surround = nch >= 6;
    st.sevenOne = nch == 8;
    st.pair = 2;
    bn::Analyzer a;
    a.displays = 0;  // the bands and the scopes are not needed; dialog detection always runs
    a.prepare(sr, st);
    bn::Transport tr;
    tr.playing = true;
    const int bs = 480;
    std::vector<std::vector<float>> buf((size_t)nch, std::vector<float>(bs));
    double ch[8] = {};
    Res r;
    const long N = (long)std::llround(secs * sr);
    long nextSecond = (long)sr;
    for (long p = 0; p < N; p += bs) {
        const int n = (int)std::min<long>(bs, N - p);
        for (int i = 0; i < n; i++) {
            for (double& v : ch)
                v = 0;
            gen((p + i) / sr, ch);
            for (int k = 0; k < nch; k++)
                buf[(size_t)k][(size_t)i] = (float)ch[k];
        }
        const float* ptr[8];
        for (int k = 0; k < nch; k++)
            ptr[k] = buf[(size_t)k].data();
        a.process(ptr, n, st, tr);
        if (p + n >= nextSecond) {
            r.speechPerSecond.push_back(a.speechNow ? 1 : 0);
            nextSecond += (long)sr;
        }
    }
    // one more empty block: the readings are brought up to date at the start of a block
    std::vector<float> zero(bs, 0.0f);
    const float* zp[8];
    for (int k = 0; k < nch; k++)
        zp[k] = zero.data();
    a.process(zp, bs, st, tr);
    r.integrated = a.integrated;
    r.dialog = a.dialog;
    r.share = a.dialogShare;
    return r;
}

// a gain that puts a signal at a level: dB
static double dbToGain(double db) {
    return std::pow(10.0, db / 20);
}

// ---------------------------------------------------------------------------------------------------------------------
//  Report
// ---------------------------------------------------------------------------------------------------------------------

static int fails = 0;

static void row(bool isCheck, const char* name, const Res& r, bool ok, const char* expect) {
    if (isCheck && !ok)
        fails++;
    const char* verdict = isCheck ? (ok ? "ok" : "FAIL") : (ok ? "as hoped" : "known limit");
    char dlg[32];
    if (r.dialog > -100)
        std::snprintf(dlg, sizeof dlg, "%6.1f", r.dialog);
    else
        std::snprintf(dlg, sizeof dlg, "    --");
    std::printf("  %-46s share %3.0f %%  dialog %s  integr. %6.1f  %-28s %s\n", name, r.share * 100, dlg, r.integrated,
                expect, verdict);
}

int main() {
    const double sr = 48000;
    std::printf("Dialog detector bench (synthetic material, %.0f kHz). LUFS values; share = part found to be dialog.\n",
                sr / 1000);

    // the voices: a male and a female voice, at a normal dialog level
    auto male = [&](unsigned seed) {
        return Voice(sr, 110, seed);
    };
    auto female = [&](unsigned seed) {
        return Voice(sr, 210, seed);
    };

    std::printf("\n-- checks (must hold)\n");

    // 1. speech alone, male and female, stereo (dual mono)
    {
        Voice v = male(1);
        Res r = run(sr, 2, 60, [&](double, double* c) { c[0] = c[1] = 0.3 * v.next(); });
        row(true, "male voice alone (stereo)", r, r.share > 0.6 && std::fabs(r.dialog - r.integrated) < 1.5,
            "share > 60 %, dialog ~ integr.");
    }
    {
        Voice v = female(2);
        Res r = run(sr, 2, 60, [&](double, double* c) { c[0] = c[1] = 0.3 * v.next(); });
        row(true, "female voice alone (stereo)", r, r.share > 0.6 && std::fabs(r.dialog - r.integrated) < 1.5,
            "share > 60 %, dialog ~ integr.");
    }
    // 2. what is not speech: sustained chords, pink-ish noise, silence
    {
        Res r = run(sr, 2, 40, [&](double t, double* c) { c[0] = c[1] = 0.2 * chords(t); });
        row(true, "sustained chords (pad, organ)", r, r.share < 0.05, "share < 5 %");
    }
    {
        std::mt19937 rng(3);
        std::normal_distribution<double> g(0, 1);
        double b0 = 0, b1 = 0, b2 = 0;
        Res r = run(sr, 2, 40, [&](double, double* c) {
            // pink noise (Paul Kellet's economy filter): wind, rain, room tone
            const double w = g(rng) * 0.05;
            b0 = 0.99765 * b0 + w * 0.0990460;
            b1 = 0.96300 * b1 + w * 0.2965164;
            b2 = 0.57000 * b2 + w * 1.0526913;
            c[0] = b0 + b1 + b2 + w * 0.1848;
            c[1] = c[0] * 0.5 + 0.5 * (g(rng) * 0.05);
        });
        row(true, "pink noise (wind, rain, room tone)", r, r.share < 0.05, "share < 5 %");
    }
    // 3. dialog scenes against music: speech 10 s, loud music (sustained chords) 10 s, in turns. The detector must
    //    find the speech parts and leave the music parts out: about half of the time is dialog.
    //    (The dialog LEVEL in this scene is a known limit, see "speech / music in turns: dialog level" below.)
    Res turns, turnsRef;
    {
        Voice v = male(4);
        turns = run(sr, 2, 80, [&](double t, double* c) {
            const bool speech = ((int)(t / 10) % 2) == 0;
            const double sp = v.next();  // the voice keeps running, only heard in its turns
            c[0] = c[1] = speech ? 0.2 * sp : 0.35 * chords(t);
        });
        // the speech parts alone, measured the same way: what the dialog reading should come to
        Voice v2 = male(4);
        turnsRef = run(sr, 2, 80, [&](double t, double* c) {
            const bool speech = ((int)(t / 10) % 2) == 0;
            const double sp = v2.next();
            c[0] = c[1] = speech ? 0.2 * sp : 0;
        });
        row(true, "speech / music in turns: share", turns, turns.share > 0.35 && turns.share < 0.6, "share 35..60 %");
    }
    // 5. 5.1 and 7.1: the voice in the centre, ambience (noise) in the surrounds
    for (int nch : {6, 8}) {
        Voice v = male(6);
        std::mt19937 rng(7);
        std::normal_distribution<double> g(0, 1);
        Biquad lp[4];
        for (auto& b : lp)
            b.lowpass(sr, 1500);
        Res r = run(sr, nch, 60, [&](double, double* c) {
            c[2] = 0.3 * v.next();
            for (int k = 0; k < nch - 4; k++)
                c[4 + k] = lp[k].run(g(rng)) * 0.01;
        });
        row(true, nch == 6 ? "5.1: voice in C, ambience in Ls/Rs" : "7.1: voice in C, ambience in the four surrounds",
            r, r.share > 0.6, "share > 60 %");
    }
    // 6. a quiet voice (whispered scenes are not covered, see the limits): 20 dB lower must still count
    {
        Voice v = male(8);
        Res r = run(sr, 2, 60, [&](double, double* c) { c[0] = c[1] = 0.03 * v.next(); });
        row(true, "quiet voice (20 dB lower)", r, r.share > 0.6, "share > 60 %");
    }

    std::printf("\n-- limits (printed, never failing: where this detector is known to be weak or borderline)\n");

    // Found with this bench, 2026-12-16 (first run): the decision lags the sound by up to about a second (it looks at
    // the last second, and holds for half a second), so at every cut from speech to loud music some music counts as
    // dialog. Four cuts to music 20 LU louder already pull the dialog reading up by about 12 LU here. In a film: a
    // scene that ends on a hard music or effects cut reads too loud. Not fixed yet: a fix changes the readings of
    // every mix, and should be checked on real mixes first (docs/dialog-detector.md).
    {
        char name[96];
        std::snprintf(name, sizeof name, "speech / music in turns: dialog level (ref %.1f)", turnsRef.integrated);
        row(false, name, turns, std::fabs(turns.dialog - turnsRef.integrated) < 1.5, "hoped: dialog ~ speech alone");
    }
    // Found with this bench, 2026-12-16: a music bed under the voice fills the gaps between the syllables, so the
    // syllable rhythm (the level movement, at least 4.5 dB) is no longer found, and the whole scene counts as no
    // dialog. Dialog over a score is everyday film, so this is the detector's biggest weakness on this bench.
    for (double bedDb : {-25.0, -15.0, -6.0}) {
        Voice v = female(5);
        Res r = run(sr, 2, 60, [&](double t, double* c) {
            const double m = chords(t) * 0.3 * dbToGain(bedDb);
            const double sp = 0.3 * v.next();
            c[0] = sp + m;
            c[1] = sp + 0.8 * m;
        });
        char name[96];
        std::snprintf(name, sizeof name, "voice over music bed (%+.0f dB)", bedDb);
        row(false, name, r, r.share > 0.5, "hoped: share > 50 %");
    }
    // the detector looks for voicing, gliding pitch, the speech band and syllable rhythm; music that has all four
    // is taken for dialog
    {
        Biquad f[3];
        f[0].bandpass(sr, 730, 6);
        f[1].bandpass(sr, 1090, 8);
        f[2].bandpass(sr, 2440, 10);
        Res r = run(sr, 2, 40, [&](double t, double* c) { c[0] = c[1] = 0.2 * singing(t, f); });
        row(false, "singing: held vowels with vibrato", r, r.share < 0.1, "hoped: share < 10 %");
    }
    {
        Res r = run(sr, 2, 40, [&](double t, double* c) { c[0] = c[1] = 0.3 * melody(t); });
        row(false, "plucked melody (guitar, piano)", r, r.share < 0.1, "hoped: share < 10 %");
    }
    // two voices at once (an overlap, a crowd): the pitch search finds no single period
    {
        Voice a = male(10), b = female(11);
        Res r = run(sr, 2, 60, [&](double, double* c) { c[0] = c[1] = 0.2 * (a.next() + b.next()); });
        row(false, "two voices at once", r, r.share > 0.5, "hoped: share > 50 %");
    }
    // a voice in a big hall: reverb smears the syllable rhythm
    {
        Voice v = male(12);
        std::vector<double> d1(1499, 0), d2(1777, 0), d3(2113, 0), d4(2399, 0);
        size_t i1 = 0, i2 = 0, i3 = 0, i4 = 0;
        Res r = run(sr, 2, 60, [&](double, double* c) {
            // four feedback combs, about 2 s of reverb
            const double x = 0.3 * v.next();
            const double y1 = d1[i1], y2 = d2[i2], y3 = d3[i3], y4 = d4[i4];
            d1[i1] = x + 0.86 * y1;
            d2[i2] = x + 0.87 * y2;
            d3[i3] = x + 0.88 * y3;
            d4[i4] = x + 0.89 * y4;
            i1 = (i1 + 1) % d1.size();
            i2 = (i2 + 1) % d2.size();
            i3 = (i3 + 1) % d3.size();
            i4 = (i4 + 1) % d4.size();
            const double wet = 0.25 * (y1 + y2 + y3 + y4);
            c[0] = x + 0.5 * wet;
            c[1] = x + 0.5 * wet;
        });
        row(false, "voice in a big hall (reverb ~2 s)", r, r.share > 0.5, "hoped: share > 50 %");
    }
    // 5.1 with the voice panned hard left: the dialog mix listens mostly to the centre
    {
        Voice v = male(13);
        Res r = run(sr, 6, 60, [&](double, double* c) { c[0] = 0.3 * v.next(); });
        row(false, "5.1: voice only in L (off-centre dialog)", r, r.share > 0.5, "hoped: share > 50 %");
    }

    std::printf(fails ? "\n%d check(s) FAILED\n" : "\nall checks passed\n", fails);
    return fails != 0;
}
