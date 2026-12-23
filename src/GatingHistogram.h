// =====================================================================================================================
//  Binocular - GatingHistogram.h
//
//  Loudness blocks sorted by their level, in bins of 0.1 LU from -70 to +10 LUFS. Integrated loudness, loudness range
//  and the dialog-gated loudness are read from it with their gates, so they are always up to date without going
//  through the whole measurement again.
//
//  Each bin keeps the number of blocks and their summed energy, so a gated mean is exact, not taken from the middle of
//  the bins.
// =====================================================================================================================

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include "Units.h"

namespace bn {

class GatingHistogram {
public:
    static constexpr int kBins = 800;

    // some blocks taken together
    struct Sum {
        double blocks = 0, energy = 0;

        bool empty() const { return !(blocks > 0.5 && energy > 0); }

        double loudness() const { return empty() ? kNoReading : energyToLufs(energy / blocks); }
    };

    void clear() {
        count.fill(0);
        energy.fill(0);
    }

    // one block in, or out again (Timecode: the same place measured once more)
    void add(double e) { change(e, 1); }

    void remove(double e) { change(e, -1); }

    // all blocks from this bin up
    Sum above(int bin) const {
        Sum s;
        for (int b = bin; b < kBins; b++) {
            s.blocks += count[(size_t)b];
            s.energy += energy[(size_t)b];
        }
        return s;
    }

    // the bin of the relative gate: this many LU under the mean loudness of all blocks
    static int gate(const Sum& all, double lu) {
        return std::max(0, (int)std::ceil((all.loudness() - lu - kAbsoluteGate) * 10));
    }

    // the level range between two shares (0..1) of the blocks from this bin up, in LU
    double spread(int bin, double lowShare, double highShare) const {
        const double blocks = above(bin).blocks;
        double sum = 0;
        int lo = -1, hi = -1;
        for (int b = bin; b < kBins; b++) {
            sum += count[(size_t)b];
            if (lo < 0 && sum >= lowShare * blocks)
                lo = b;
            if (hi < 0 && sum >= highShare * blocks)
                hi = b;
        }
        return std::max(0.0, (hi - lo) * 0.1);
    }

private:
    // below -70 LUFS nothing is counted: that is the absolute gate of BS.1770
    // (2026-12-23: a broken sample, "not a number" or infinite, ends here too. Before, it was written far outside the
    // table, which could take the DAW down.)
    void change(double e, double sign) {
        const double lufs = energyToLufs(e);
        if (lufs < kAbsoluteGate || !std::isfinite(lufs))
            return;
        const int b = std::min(kBins - 1, (int)std::floor((lufs - kAbsoluteGate) * 10));
        count[(size_t)b] += sign;
        energy[(size_t)b] += sign * e;
    }

    std::array<double, kBins> count{}, energy{};
};

}  // namespace bn
