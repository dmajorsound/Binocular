// =====================================================================================================================
//  Binocular - DialogDetector.h
//
//  Is this dialog? Binocular's own detector, for the dialog-gated loudness. It listens to a band-limited mix, its
//  voicing (pitch periodicity), its share of the energy and the syllable rhythm of its level. Decided per 100 ms slot,
//  held for half a second. The rules and their known limits: DialogDetector.cpp and docs/dialog-detector.md.
// =====================================================================================================================

#pragma once

#include <array>
#include <vector>

namespace bn {

class DialogDetector {
public:
    DialogDetector();

    void prepare(double sampleRate);  // the band-pass and the time steps for this sample rate
    void reset();                     // a new measurement

    // One sample of the mix that carries the dialog. denormal: a tiny offset (see Analyzer::process).
    void process(double mix, double denormal);

    // The 100 ms slot is over (it had this many samples): was it dialog?
    bool finishSlot(long long samples);

private:
    // one second-order filter section with its memory
    struct Section {
        double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;

        void clear() { x1 = x2 = y1 = y2 = 0; }

        double process(double x, double denormal) {
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y + denormal;
            return y;
        }
    };

    static Section design(double hz, bool highPass, double sampleRate);

    double pitch(double& periodicity) const;  // the slot's pitch in Hz (0: none) and how periodic it is, 0..1
    double levelMovement() const;             // how much the level of the last second moves, dB
    bool gliding() const;                     // the pitch moves from slot to slot

    double sampleRate = 48000;
    Section highPass, lowPass;  // band-pass 250 Hz .. 3.5 kHz

    // the slot being filled
    double bandSum = 0, fullSum = 0;
    std::vector<double> band8k;  // the band-limited mix at ~8 kHz, one slot
    double decimAcc = 0;
    int decim = 6, decimCount = 0;

    // level of the last 40 sub-frames of 25 ms (1 s), dB
    std::array<double, 40> subDb{};
    double subSum = 0;
    int subLen = 1200, subCount = 0, subPos = 0, subFilled = 0;

    // the last 10 slots
    struct Slot {
        bool voiced = false;
        double ratio = 0;  // speech-band share
        double pitch = 0;  // Hz (0 = not voiced)
    };

    std::array<Slot, 10> slots{};
    int slotPos = 0;
    double hold = 0;  // seconds the dialog state still holds
};

}  // namespace bn
