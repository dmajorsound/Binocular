// =====================================================================================================================
//  Binocular - Scopes.h
//
//  What the two scopes draw: the goniometer's trace (stereo, or the downmix) and the vectorscope's (5.1 and 7.1). They
//  fill ScopeReadings, on the audio thread, and rest while no window is open.
// =====================================================================================================================

#pragma once

#include <array>
#include "Readings.h"
#include "Speakers.h"

namespace bn {

class Goniometer {
public:
    explicit Goniometer(ScopeReadings& readings) : out(readings) {}

    void clear();

    // one sample, rotated by 45 degrees: mid straight up, left to the upper left
    void process(double left, double right) {
        out.gonioX[(size_t)pos] = (float)((right - left) * 0.70711);
        out.gonioY[(size_t)pos] = (float)((left + right) * 0.70711);
        pos = (pos + 1) & (ScopeReadings::kGonioSize - 1);
    }

    // after a block: the window may draw up to here
    void endBlock() { out.gonioWrite.store(pos, std::memory_order_release); }

private:
    ScopeReadings& out;
    int pos = 0;
};

class Vectorscope {
public:
    explicit Vectorscope(ScopeReadings& readings);

    void prepare(double sampleRate);

    // one sample of every channel (6 or 8)
    void process(const double* x, int channels);

private:
    static constexpr int kMaxCh = ScopeReadings::kMaxCh;
    static constexpr int kStep = 32;  // samples per point of the trace

    // where each speaker sits: x to the right, y to the front
    struct Directions {
        std::array<double, kMaxCh> x{}, y{};
        explicit Directions(const SpeakerSet& set);
    };

    void addPoint(const Directions& to, int channels);

    ScopeReadings& out;
    const Directions to51, to71;
    double k = 0;                         // averaging of the channel levels, per sample
    std::array<double, kMaxCh> energy{};  // per channel, since the last point
    int count = 0;
};

}  // namespace bn
