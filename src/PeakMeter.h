// =====================================================================================================================
//  Binocular - PeakMeter.h
//
//  How one peak meter moves: up at once, down 20 dB per second, with a line that holds the highest peak for 2 seconds
//  before it falls as well.
// =====================================================================================================================

#pragma once

#include <algorithm>

namespace bn {

class PeakMeter {
public:
    // the highest peak since the last frame (dB) and the time since then (seconds)
    void feed(double db, double seconds) {
        shown = std::max(db, shown - kFall * seconds);
        if (db >= held) {
            held = db;
            heldFor = 0;
            return;
        }
        heldFor += seconds;
        if (heldFor > kHoldTime)
            held = std::max(shown, held - kFall * seconds);
    }

    double level() const { return shown; }

    double hold() const { return held; }

private:
    static constexpr double kFall = 20, kHoldTime = 2;  // dB per second, seconds
    double shown = -120, held = -120, heldFor = 0;
};

}  // namespace bn
