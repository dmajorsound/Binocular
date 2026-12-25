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
    std::vector<double> levels;  // the loudness per column (MixColumn::level)
    std::vector<Outlier> outliers;
    long long firstSlot = 0, lastSlot = -1;  // what the columns cover

    // nowMs: the time in milliseconds
    void refresh(const Analyzer& an, const Target& target, int columns, double nowMs) {
        if (nowMs - workedOut <= 250 && &target == workedOutFor && columns == columnsWanted)
            return;
        levels.clear();
        for (const MixColumn& column : mixColumns(an, target, columns, firstSlot, lastSlot))
            levels.push_back(column.level);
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
