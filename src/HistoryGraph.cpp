// =====================================================================================================================
//  Binocular - HistoryGraph.cpp
//
//  The loudness history graph (see HistoryGraph.h).
// =====================================================================================================================

#include "HistoryGraph.h"

#include <algorithm>
#include "Timeline.h"

namespace bn {

// the memory is reserved here, once, so the audio thread never allocates
HistoryGraph::HistoryGraph(LoudnessReadings& readings) : out(readings), ring((size_t)Timeline::kSlots) {
}

// 1, 5, 15, 30 minutes, 1, 2, 5 hours
int HistoryGraph::spanSlots(int span) {
    static constexpr int slots[7] = {600, 3000, 9000, 18000, 36000, 72000, 180000};
    return slots[std::clamp(span, 0, 6)];
}

int HistoryGraph::stepOf(long long slot) const {
    return (int)((slot % slotsShown) * LoudnessReadings::kSteps / slotsShown);
}

void HistoryGraph::addToStep(long long slot, double energy) {
    const int step = stepOf(slot);
    out.stepEnergy[(size_t)step] += energy;
    out.stepCount[(size_t)step] += 1;
    out.newestStep = step;
}

void HistoryGraph::clear() {
    out.stepEnergy.fill(0);
    out.stepCount.fill(0);
    out.newestStep = -1;
    out.historyCount = 0;
}

void HistoryGraph::setSpan(int newSpan) {
    if (newSpan == span)
        return;
    span = newSpan;
    slotsShown = spanSlots(span);
    out.stepEnergy.fill(0);
    out.stepCount.fill(0);
    out.newestStep = -1;
    for (long long slot = std::max(0LL, out.historyCount - slotsShown); slot < out.historyCount; slot++)
        addToStep(slot, ring[(size_t)(slot % (long long)ring.size())]);
}

// The graph runs in a circle: at a new step, what the last round left there goes first.
void HistoryGraph::add(double energy) {
    const long long slot = out.historyCount;
    ring[(size_t)(slot % (long long)ring.size())] = energy;
    const int step = stepOf(slot);
    if (step != out.newestStep)
        out.stepEnergy[(size_t)step] = out.stepCount[(size_t)step] = 0;
    addToStep(slot, energy);
    out.historyCount++;
}

}  // namespace bn
