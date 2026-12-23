// =====================================================================================================================
//  Binocular - Units.h
//
//  The conversions between what is measured (energy, linear peaks) and what is shown (LUFS, dB), in one place.
//
//  Why a file of its own (2026-12-23, Bernd's wish to tidy up the code): the same formula stood in the analyzer, the
//  spec check, the report and four times in the window. One of them changed alone would have made the window, the
//  report and the measurement disagree.
// =====================================================================================================================

#pragma once

#include <cmath>

namespace bn {

// what a reading says when there is nothing to read (far below anything audible)
inline constexpr double kNoReading = -200;

// the quietest loudness that counts: the absolute gate of ITU-R BS.1770, LUFS
inline constexpr double kAbsoluteGate = -70;

// mean square energy of the K-weighted signal -> LUFS (ITU-R BS.1770)
inline double energyToLufs(double e) {
    return e > 0 ? -0.691 + 10 * std::log10(e) : kNoReading;
}

// a linear peak (1 = full scale) -> dB
inline double peakToDb(double linear) {
    return linear > 0 ? 20 * std::log10(linear) : kNoReading;
}

}  // namespace bn
