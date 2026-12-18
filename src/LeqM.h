// =====================================================================================================================
//  Binocular - LeqM.h
//
//  Leq(m) after ISO 21727: the loudness measure of cinema trailers (TASA: at most 85 dB Leq(m)) and cinema ads
//  (SAWA practice: at most 82 dB). Plain C++, no JUCE.
//
//  Why (2026-12-18, Bernd's wish: "build in a Leq(m) metering method for cinema trailers"): cinema does not deliver in
//  LUFS. Trailers are limited by the Trailer Audio Standards Association in Leq(m), a level that uses the M-weighting
//  of ISO 21727, counts the channels by their cinema calibration and averages the whole trailer without a gate. On
//  2026-12-16 a "Cinema" LUFS target was rejected because no LUFS value for cinema exists; this is the real method.
//
//  How it is measured (ISO 21727, sections 3 and 4.2):
//    1. every channel is scaled to its replay level: L, C, R at 85 dB, the surrounds at 82 dB (Table 2), so a
//       surround counts 3 dB lower; the LFE counts like the fronts (the "subwoofer" row of Table 2: 85 dB)
//    2. every channel goes through the M-weighting: the ITU-R 468 curve without its quasi-peak detector, moved down
//       5.6 dB so it is 0 dB at 2 kHz (Table 1)
//    3. the weighted channels are squared and added (energy, phase ignored), then averaged over the whole programme
//    4. dB: -20 dBFS (RMS, AES17: a full-scale sine is 0 dBFS) is the reference level and reads 85 dB. In mean-square
//       terms -20 dBFS is 10^-2 / 2, so Leq(m) = 10 log10(mean weighted power) + 108.01 (85 + 20 + 3.01).
//
//  The filter: the analog response of ITU-R 468 in its published closed form (ITU-R BS.468-4; the same formula is on
//  the Wikipedia page "ITU-R 468 noise weighting"), split into three second-order sections and turned digital with
//  the bilinear transform at 8 times the sample rate, each pole pre-warped. Why 8x (2026-12-18, found by the test):
//  at the plain rate the bilinear transform squeezes the curve toward Nyquist, so 16 kHz at 48 kHz would read about
//  20 dB too low (far outside the ±1.65 dB of Table 1). 4x with pre-warping was tried first and still read 20 kHz
//  1.7 dB low; 8x keeps every row of Table 1 inside its tolerance at 44.1, 48 and 96 kHz (tests/reportcheck.cpp
//  checks them all; worst row -0.47 dB at 20 kHz, 44.1 kHz). An FIR of the curve was rejected: it needs thousands of
//  taps to reach -35 dB at 31.5 Hz, too heavy for the audio thread.
//  The upsampler is a polyphase Kaiser-windowed sinc, 16 taps per phase. Its cutoff sits 10 % above the old Nyquist
//  (factor 1.1) because at 1.0 the sinc already droops at 20 kHz when the host runs at 44.1 kHz; the images this lets
//  through lie above the old Nyquist, where the M curve is far down, so they add nothing measurable.
//  Cost (2026-12-18, 60 s of audio, one core of the build machine): stereo 0.8 % -> 2.3 %, 5.1 2.2 % -> 6.9 %.
// =====================================================================================================================

#pragma once

#include <array>
#include <vector>

namespace bn {

class LeqM {
public:
    static constexpr int kMaxChannels = 8;
    static constexpr double kOffsetDb = 108.0103;  // 85 dB at -20 dBFS RMS (see above)

    // a new sample rate; the channel weights after ISO 21727 Table 2 for this layout (2: L R, 6: L R C LFE Ls Rs)
    void prepare(double sampleRate, int channels, bool countLfe);

    // all channels of one sample: the M-weighted power of this sample, channel-weighted and summed (mean of the four
    // oversampled values). Add these up and divide by their number for the mean power.
    double process(const double* x);

    void reset();  // the filters' memory cleared (a new measurement)

    // the M-weighting's gain at a frequency (dB), as the digital filter has it, for the tests
    double responseDb(double hz) const;

    static double toDb(double meanPower);  // mean weighted power -> dB Leq(m); -200 for none

private:
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };

    static constexpr int kOver = 8, kTaps = 16;  // oversampling, taps per phase
    int channels = 2;
    double rate = 48000;
    std::array<double, kMaxChannels> weight{};
    std::array<Biquad, 3> sec{};
    double gain = 1;
    std::array<double, kOver * kTaps> coef{};
    std::array<std::array<double, kTaps>, kMaxChannels> hist{};
    std::array<std::array<double, 6>, kMaxChannels> z{};  // filter state: 3 sections, 2 each
    int pos = 0;
};

}  // namespace bn
