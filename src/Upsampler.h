// =====================================================================================================================
//  Binocular - Upsampler.h
//
//  Reads the signal between the samples: a polyphase interpolation filter, used by the true peak meter (4x) and by
//  Leq(m) (8x). Each user designs its own filter curve; the filtering itself is the same and lives here once.
//
//  This is the busiest loop of the whole plug-in, so how it runs matters (2026-12-23, Bernd's wish for performance):
//    - the coefficients lie tap by tap with all phases side by side, so the processor works out several of the
//      in-between points at once (its vector unit) instead of one after the other
//    - every sample is stored twice, one filter length apart, so the filter always reads one straight run of memory
//      and never has to wrap around in the middle
//  The order of the additions within each point is the same as before, so the results are identical to the last bit.
//  Rejected: single precision (faster still, but the readings would change slightly), and hand-written vector
//  instructions (separate code for Intel and Apple Silicon to maintain).
// =====================================================================================================================

#pragma once

#include <array>
#include <cstddef>

namespace bn {

// the modified Bessel function I0, for the Kaiser window both filters use
inline double besselI0(double x) {
    double s = 1, t = 1;
    for (int k = 1; k < 30; k++) {
        t *= (x / (2 * k)) * (x / (2 * k));
        s += t;
    }
    return s;
}

template <int Taps, int MaxPhases>
class Upsampler {
public:
    using Curve = std::array<double, (size_t)(Taps* MaxPhases)>;

    // the last samples of one channel, newest first
    struct History {
        std::array<double, 2 * Taps> x{};
        int pos = 0;

        void push(double v) {
            pos = pos > 0 ? pos - 1 : Taps - 1;
            x[(size_t)pos] = x[(size_t)(pos + Taps)] = v;
        }
    };

    // the filter curve at `phases` times the sample rate, cut into its phases; each phase is scaled to a gain of 1
    void design(const Curve& h, int phases) {
        coef.fill(0);
        for (int p = 0; p < phases; p++) {
            double sum = 0;
            for (int k = 0; k < Taps; k++)
                sum += h[(size_t)(p + phases * k)];
            for (int k = 0; k < Taps; k++)
                coef[(size_t)(k * MaxPhases + p)] = h[(size_t)(p + phases * k)] / sum;
        }
    }

    // the points between the newest samples of a channel, one per phase
    void points(const History& hist, double* out) const {
        double acc[MaxPhases] = {};
        const double* newest = hist.x.data() + hist.pos;
        const double* c = coef.data();
        for (int k = 0; k < Taps; k++, c += MaxPhases)
            for (int p = 0; p < MaxPhases; p++)
                acc[p] += c[p] * newest[k];
        for (int p = 0; p < MaxPhases; p++)
            out[p] = acc[p];
    }

private:
    Curve coef{};  // tap by tap, all phases of a tap side by side
};

}  // namespace bn
