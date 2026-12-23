// =====================================================================================================================
//  Binocular - Scopes.cpp
//
//  The traces of the goniometer and the vectorscope (see Scopes.h).
// =====================================================================================================================

#include "Scopes.h"

#include <cmath>
#include <limits>

namespace bn {

void Goniometer::clear() {
    out.gonioX.fill(0);
    out.gonioY.fill(0);
    pos = 0;
    endBlock();
}

// worked out once, here, instead of at every point (2026-12-23); the LFE has no direction and stays at 0
Vectorscope::Directions::Directions(const SpeakerSet& set) {
    for (int c = 0; c < set.channels; c++) {
        if (c == kLfe)
            continue;
        x[(size_t)c] = std::sin(set.angles[c]);
        y[(size_t)c] = std::cos(set.angles[c]);
    }
}

Vectorscope::Vectorscope(ScopeReadings& readings) : out(readings), to51(speakerSet(6)), to71(speakerSet(8)) {
}

// fast (30 ms): the speaker shape moves with the music
void Vectorscope::prepare(double sampleRate) {
    k = 1 - std::exp(-1 / (0.03 * sampleRate));
}

void Vectorscope::process(const double* x, int channels) {
    for (int c = 0; c < channels; c++) {
        const double power = x[c] * x[c];
        out.channelPower[(size_t)c] += (power - out.channelPower[(size_t)c]) * k;
        energy[(size_t)c] += power;
    }
    if (++count >= kStep)
        addPoint(channels == 8 ? to71 : to51, channels);
}

// The energy vector: the energies of the speakers as weights on their directions; its length says how focused the
// sound is.
void Vectorscope::addPoint(const Directions& to, int channels) {
    double sum = 0, x = 0, y = 0;
    for (int c = 0; c < channels; c++) {
        if (c == kLfe)
            continue;
        const double e = energy[(size_t)c];
        sum += e;
        x += e * to.x[(size_t)c];
        y += e * to.y[(size_t)c];
    }
    const int pos = out.vecWrite.load(std::memory_order_relaxed);
    const bool heard = sum > kStep * 1e-10;  // about -100 dBFS
    const float silent = std::numeric_limits<float>::quiet_NaN();
    out.vecX[(size_t)pos] = heard ? (float)(x / sum) : silent;
    out.vecY[(size_t)pos] = heard ? (float)(y / sum) : silent;
    out.vecWrite.store((pos + 1) & (ScopeReadings::kVecSize - 1), std::memory_order_release);
    energy.fill(0);
    count = 0;
}

}  // namespace bn
