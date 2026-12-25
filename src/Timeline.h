// =====================================================================================================================
//  Binocular - Timeline.h
//
//  The loudness measurement, slot by slot: a ring of 100 ms slots that keeps the last five hours.
//
//  Why (2026-12-16, Bernd's wish for a loudness history over the whole mix and a report): the history graph only keeps
//  360 steps of the chosen span, and only the momentary energy. The timeline already held momentary and short-term for
//  up to 5 hours; it now also keeps each slot's true peak, and the first and last measured slot, so the window and the
//  report can read the whole mix. A second, separate recording for the report was rejected: it would double the memory
//  and could disagree with the numbers on screen.
//  Read from the window without a lock, like the other readings (a slot may be one block old).
// =====================================================================================================================

#pragma once

#include <cstddef>
#include <vector>

namespace bn {

// One slot, 40 bytes (2026-12-23: before, every value had a list of its own; together, one slot is one place in memory)
struct SlotReading {
    double momentary = 0;      // energy of the 400 ms block ending in this slot (0: not a full block yet)
    double shortTerm = 0;      // energy of the 3 s window ending in this slot (0: not a full window yet)
    double leqm = 0;           // M-weighted power of this slot (Leq(m), 2026-12-18)
    double shortTermLeqm = 0;  // M-weighted power of the same 3 s, for the loud moments of cinema (2026-12-25)
    float truePeak = 0;        // the highest true peak in this slot, linear
    bool used = false;         // measured
    bool dialog = false;       // the detector heard dialog
};

class Timeline {
public:
    static constexpr int kSlots = 180000;  // 5 hours of 100 ms

    // the memory is reserved here, once, so the audio thread never allocates
    Timeline() : slots((size_t)kSlots) {}

    SlotReading& operator[](long long slot) { return slots[index(slot)]; }

    const SlotReading& operator[](long long slot) const { return slots[index(slot)]; }

    // Empties the slots from first to last. Only the measured part, because a reset runs on the audio thread and
    // emptying all five hours there took most of a millisecond (2026-12-23).
    void clear(long long first, long long last) {
        if (last - first >= kSlots - 1)
            first = last - (kSlots - 1);
        for (long long s = first; s <= last; s++)
            (*this)[s] = {};
    }

private:
    // the place of a slot in the ring; slots before the project start are negative
    static size_t index(long long slot) { return (size_t)(((slot % kSlots) + kSlots) % kSlots); }

    std::vector<SlotReading> slots;
};

}  // namespace bn
