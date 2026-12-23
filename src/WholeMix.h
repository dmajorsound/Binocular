// =====================================================================================================================
//  Binocular - WholeMix.h
//
//  The whole mix as the graph shows it: its loudness in columns and its outliers. A long mix has up to 180000 slots to
//  read, so this is worked out four times per second (and at once when the target or the width changes), not in every
//  frame.
// =====================================================================================================================

#pragma once

#include "SpecCheck.h"

namespace bn {

struct WholeMix {
    std::vector<double> lufs;  // one value per column; kNoReading: nothing to show there
    std::vector<Outlier> outliers;
    long long firstSlot = 0, lastSlot = -1;  // what the columns cover

    // nowMs: the time in milliseconds
    void refresh(const Analyzer& an, const Target& target, int columns, double nowMs) {
        if (nowMs - workedOut <= 250 && &target == workedOutFor && columns == columnsWanted)
            return;
        lufs.clear();
        for (const MixColumn& column : mixColumns(an, columns, firstSlot, lastSlot))
            lufs.push_back(column.lufs > kAbsoluteGate ? column.lufs : kNoReading);
        outliers = findOutliers(an, target);
        workedOut = nowMs;
        workedOutFor = &target;
        columnsWanted = columns;
    }

private:
    double workedOut = -1e9;
    const Target* workedOutFor = nullptr;  // the targets are one fixed table (Targets.h)
    int columnsWanted = 0;
};

}  // namespace bn
