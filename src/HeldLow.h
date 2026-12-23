// =====================================================================================================================
//  Binocular - HeldLow.h
//
//  A held low: the lowest value of a reading stays visible for a while. Used for the correlation and the mono loss of
//  every band and for the total correlation.
// =====================================================================================================================

#pragma once

#include <algorithm>

namespace bn {

// One step of time for a held low (held) and how long it has been held (heldFor, seconds).
//   mode 0: no hold    mode 1: 3 seconds, then back at `release` per second    mode 2: until cleared
inline void holdLow(double& held, double& heldFor, double now, int mode, double seconds, double release, bool clear) {
    if (mode == 0 || now < held || clear) {
        held = now;
        heldFor = 0;
        return;
    }
    heldFor += seconds;
    if (mode == 1 && heldFor > 3)
        held = std::min(now, held + seconds * release);
}

}  // namespace bn
