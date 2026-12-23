// =====================================================================================================================
//  Binocular - TotalMeter.cpp
//
//  The full-signal readings (see TotalMeter.h).
// =====================================================================================================================

#include "TotalMeter.h"

#include <algorithm>
#include <cmath>
#include "HeldLow.h"

namespace bn {

static constexpr double kTiny = 1e-24;  // guards against log(0) and division by 0

void TotalMeter::reset() {
    cross = powerL = powerR = 0;
    heldFor = 0;
    out.total = 0;
    out.totalValid = false;
    out.totalHeld = 1;
}

void TotalMeter::beginBlock(const Settings& s, int samples, bool clear) {
    k = 1 - std::exp(-1000 / (std::max(1.0, s.averagingMs) * sampleRate));

    const auto dB = [](double power) {
        return 10 * std::log10(power + kTiny);
    };
    const double both = std::sqrt(std::fabs(powerL * powerR));
    out.total = both > kTiny ? std::max(-1.0, std::min(1.0, cross / both)) : 0;
    out.levelL = dB(powerL);
    out.levelR = dB(powerR);

    // balance (left over right) and width (side over mid), for the goniometer page
    out.balanceDb = out.levelL - out.levelR;
    out.widthDb = dB((powerL + powerR - 2 * cross) * 0.5) - dB((powerL + powerR + 2 * cross) * 0.5);

    out.totalValid = out.levelL > -100 || out.levelR > -100;
    if (out.totalValid) {
        holdLow(out.totalHeld, heldFor, out.total, s.hold, samples / sampleRate, 0.5, clear);
    } else if (clear) {
        out.totalHeld = 1;
        heldFor = 0;
    }
}

}  // namespace bn
