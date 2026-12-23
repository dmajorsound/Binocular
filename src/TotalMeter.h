// =====================================================================================================================
//  Binocular - TotalMeter.h
//
//  The full signal, as on a classic correlation meter: correlation, its held low, balance and width. It fills
//  TotalReadings. It only keeps three running averages, so it runs on the audio thread at every block.
// =====================================================================================================================

#pragma once

#include "Readings.h"
#include "Settings.h"

namespace bn {

class TotalMeter {
public:
    explicit TotalMeter(TotalReadings& readings) : out(readings) {}

    void prepare(double newSampleRate) { sampleRate = newSampleRate; }

    void reset();  // other signals are compared from now on

    // before a block of this many samples: the readings so far, and the averaging for this block
    void beginBlock(const Settings& s, int samples, bool clear);

    // one sample of the two sides
    void process(double left, double right) {
        cross += (left * right - cross) * k;
        powerL += (left * left - powerL) * k;
        powerR += (right * right - powerR) * k;
    }

private:
    TotalReadings& out;
    double sampleRate = 48000;
    double k = 0;                              // averaging per sample
    double cross = 0, powerL = 0, powerR = 0;  // the averages
    double heldFor = 0;                        // seconds
};

}  // namespace bn
