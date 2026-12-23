// =====================================================================================================================
//  Binocular - TruePeak.h
//
//  The true peak meter (ITU-R BS.1770 annex 2): the highest value of each channel, also between the samples.
// =====================================================================================================================

#pragma once

#include <array>
#include "Upsampler.h"

namespace bn {

class TruePeak {
public:
    static constexpr int kMaxCh = 8;

    void prepare(double sampleRate);  // the interpolation filter for this sample rate
    void reset();                     // forget the last samples (a new measurement)

    // One sample of every channel; returns the highest peak of all channels at this sample (linear). known: the peak
    // the caller already has; a sample that stays below it may come back lower than it is (see TruePeak.cpp).
    double process(const double* x, int channels, double known);

    // the highest peak of a channel since the last call
    float takeBlockPeak(int channel);

private:
    static constexpr int kTaps = 24, kMaxOver = 4;  // taps per phase, oversampling

    struct Channel {
        Upsampler<kTaps, kMaxOver>::History history;
        double last = 0, beforeLast = 0;  // the last two oversampled values (magnitude): the peak between them
        float blockPeak = 0;
    };

    int oversample = 4;
    Upsampler<kTaps, kMaxOver> upsampler;
    std::array<Channel, kMaxCh> ch{};
};

}  // namespace bn
