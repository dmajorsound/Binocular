// =====================================================================================================================
//  Binocular - HistoryGraph.h
//
//  The loudness history graph: the chosen span (1 minute to 5 hours) divided into 360 steps, each the mean momentary
//  energy of its slots. It fills LoudnessReadings::stepEnergy, stepCount, newestStep and historyCount.
//
//  Every slot is kept too (up to 5 hours), so another span can be drawn at once from what was already measured.
// =====================================================================================================================

#pragma once

#include <vector>
#include "Readings.h"

namespace bn {

class HistoryGraph {
public:
    explicit HistoryGraph(LoudnessReadings& readings);

    // how many 100 ms slots one span covers (span: 0..6 = 1, 5, 15, 30 min, 1, 2, 5 h)
    static int spanSlots(int span);

    void clear();             // a new measurement
    void setSpan(int span);   // another span: the 360 steps are built again from the kept slots
    void add(double energy);  // the momentary energy of one more slot

private:
    int stepOf(long long slot) const;  // the step a slot belongs to
    void addToStep(long long slot, double energy);

    LoudnessReadings& out;
    std::vector<double> ring;  // momentary energy of every measured slot, in order
    int span = -1;             // the span the steps are built for
    int slotsShown = 0;        // its length in slots
};

}  // namespace bn
