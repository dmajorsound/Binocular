// =====================================================================================================================
//  Binocular - ReferenceCurve.h
//
//  The reference of the correlation and mono loss pages: the bands as they were at one moment ("Capture"), kept to
//  compare before and after. It belongs to the band layout it was taken with and drops itself when that changes.
// =====================================================================================================================

#pragma once

#include "Readings.h"

namespace bn {

class ReferenceCurve {
public:
    bool isOn() const { return on; }

    void clear() { on = false; }

    void capture(const BandReadings& now) {
        corr = now.corr;
        monoLoss = now.monoLoss;
        valid = now.hasSignal;
        bands = now.bands;
        setup = now.setupCount;
        on = true;
    }

    // another number of bands, or the same bands laid out anew: the curve no longer fits
    void dropIfOutdated(const BandReadings& now) {
        if (bands != now.bands || setup != now.setupCount)
            on = false;
    }

    std::array<double, BandReadings::kMaxBands> corr{}, monoLoss{};
    std::array<bool, BandReadings::kMaxBands> valid{};  // the band had a signal

private:
    bool on = false;
    int bands = 0, setup = -1;
};

}  // namespace bn
