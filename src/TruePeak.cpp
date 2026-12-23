// =====================================================================================================================
//  Binocular - TruePeak.cpp
//
//  The true peak meter (see TruePeak.h).
// =====================================================================================================================

#include "TruePeak.h"

#include <algorithm>
#include <cmath>

namespace bn {

static constexpr double kPi = 3.141592653589793;

// True peak: 4x oversampling up to 96 kHz, 2x above. The interpolation filter is a Kaiser-windowed sinc with 24
// taps per phase (flat up to 0.45 of the sample rate). Between two oversampled points, process() also takes the top
// of the parabola through three of them, so a peak between the points is not missed (tests/ebucheck.cpp: within
// 0.07 dB up to 0.45 of the sample rate).
void TruePeak::prepare(double sampleRate) {
    oversample = sampleRate < 100000 ? 4 : 2;
    const int L = kTaps * oversample;
    const double c = (L - 1) / 2.0, beta = 8.0;
    Upsampler<kTaps, kMaxOver>::Curve h{};
    for (int t = 0; t < L; t++) {
        const double x = (t - c) / oversample;  // in input samples; never 0, the middle lies between two taps
        const double r = (t - c) / (c + 1);
        const double w = besselI0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / besselI0(beta);
        h[(size_t)t] = std::sin(kPi * x) / (kPi * x) * w;
    }
    upsampler.design(h, oversample);
}

void TruePeak::reset() {
    ch.fill({});
}

// The parabola costs a division, and whether one is needed changes from sample to sample, which slows a processor down
// more than the arithmetic does. Its top is never more than 1/8 above its middle point (a, v >= 0), so where even that
// stays below the peaks known already, it is skipped: no reading can change (2026-12-23, Bernd's wish for performance).
double TruePeak::process(const double* x, int channels, double known) {
    double all = 0;
    for (int i = 0; i < channels; i++) {
        Channel& c = ch[(size_t)i];
        c.history.push(x[i]);
        double point[kMaxOver];
        upsampler.points(c.history, point);

        const double worthALook = std::min(known, (double)c.blockPeak) * 0.88;  // a little under 1 / 1.125
        double p = std::fabs(x[i]);
        double a = c.beforeLast, b = c.last;
        for (int ph = 0; ph < oversample; ph++) {
            const double v = std::fabs(point[ph]);
            if (b > worthALook && b >= a && b >= v) {
                // b a local maximum: the top of the parabola through a, b, v
                const double den = 2 * b - a - v;
                if (den > 1e-12)
                    p = std::max(p, b + (a - v) * (a - v) / (8 * den));
            }
            p = std::max(p, v);
            a = b;
            b = v;
        }
        c.beforeLast = a;
        c.last = b;
        c.blockPeak = std::max(c.blockPeak, (float)p);
        all = std::max(all, p);
    }
    return all;
}

float TruePeak::takeBlockPeak(int channel) {
    const float p = ch[(size_t)channel].blockPeak;
    ch[(size_t)channel].blockPeak = 0;
    return p;
}

}  // namespace bn
