// =====================================================================================================================
//  Binocular - KWeighting.h
//
//  The K-weighting of ITU-R BS.1770 (a high shelf, then a high-pass) and its channel weights: what turns a sample of
//  every channel into the loudness power of that moment.
// =====================================================================================================================

#pragma once

namespace bn {

class KWeighting {
public:
    static constexpr int kMaxCh = 8;

    void prepare(double sampleRate);  // the two filters for this sample rate
    void reset();                     // the filters' memory cleared (a new measurement)

    // one sample of every channel (2, 6 or 8): the weighted power of all channels together
    double process(const double* x, int channels, double denormal);

private:
    // N channels side by side, so the processor's vector unit filters several at once
    template <int N>
    double run(const double* x, double denormal);

    double sb0 = 0, sb1 = 0, sb2 = 0, sa1 = 0, sa2 = 0;  // the shelf
    double ha1 = 0, ha2 = 0;                             // the high-pass (its b0 b1 b2 are always 1 -2 1)
    double z[4][kMaxCh] = {};                            // memory per channel: shelf z1 z2, high-pass z1 z2
};

}  // namespace bn
