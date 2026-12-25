// =====================================================================================================================
//  Binocular - Readings.h
//
//  Everything Binocular measures, as plain values: one group per part of the measuring. Each part fills its own group;
//  the window, the spec check and the report only read them.
//
//  They are written while the window reads, without a lock: a reading may be one block old, which a meter never shows.
//
//  Why groups of their own (2026-12-23, Bernd's wish for clean, structured code): before, the readings stood in the
//  Analyzer class between its inner workings, and every part of the measuring could change every one of them. Now it
//  is plain which part writes what. bn::Analyzer passes all groups on (an.integrated, an.corr ...), so nothing that
//  reads them had to change. Rejected: getter functions for each value (some sixty functions that only pass on).
// =====================================================================================================================

#pragma once

#include <array>
#include <cstddef>
#include <atomic>
#include "Units.h"

namespace bn {

// ---- the frequency bands (filled by BandAnalyzer)
struct BandReadings {
    static constexpr int kMaxBands = 256;

    int bands = 64;      // bands in use
    int setupCount = 0;  // counts every new band layout (the editor drops its reference curve)
    double lowHz = 20, highHz = 20000;
    std::array<double, kMaxBands> corr{}, level{}, monoLoss{}, corrHeld{}, monoHeld{}, centerHz{};
    std::array<bool, kMaxBands> hasSignal{};

    // time offset and polarity between the sides
    bool offsetFound = false;
    double offsetSamples = 0;  // negative: the second side (right) is late
    int polarity = 1;
};

// ---- the full signal (filled by TotalMeter)
struct TotalReadings {
    double total = 0, totalHeld = 1;  // correlation
    bool totalValid = false;
    double levelL = kNoReading, levelR = kNoReading, balanceDb = 0, widthDb = -60;
};

// ---- the two scopes (filled by Goniometer and Vectorscope)
struct ScopeReadings {
    // kMaxCh: the most channels Binocular reads (7.1; 2026-12-16, before: 6 for 5.1)
    static constexpr int kMaxCh = 8;

    // goniometer: side (x) and mid (y) of the last samples, the write position
    static constexpr int kGonioSize = 8192;  // goniometer ring (a power of 2)
    std::array<float, kGonioSize> gonioX{}, gonioY{};
    std::atomic<int> gonioWrite{0};

    // 5.1 / 7.1 vectorscope: where the sound comes from. Every 32 samples the energy vector of the speakers (their
    // angles: Speakers.h): x to the right, y to the front, length 0..1 (1 = one speaker alone, toward 0 = spread over
    // all). Silence is stored as NaN.
    static constexpr int kVecSize = 4096;
    std::array<float, kVecSize> vecX{}, vecY{};
    std::atomic<int> vecWrite{0};
    std::array<double, kMaxCh> channelPower{};  // per channel, averaged over 30 ms
};

// ---- loudness and true peak (filled by LoudnessMeter)
struct LoudnessReadings {
    static constexpr int kMaxCh = 8;
    static constexpr int kSteps = 360;  // history graph steps

    int channels = 2;  // 2, 6 (5.1) or 8 (7.1)
    bool measuring = false;
    double dialog = kNoReading;  // dialog-gated integrated loudness (only the parts found to be dialog)
    double dialogShare = 0;      // how much of the measurement is dialog, 0..1
    bool speechNow = false;      // the detector hears dialog right now
    double momentary = kNoReading, shortTerm = kNoReading, integrated = kNoReading, range = -1;
    double truePeakMax = 0;  // linear, 0 = none yet
    double momentaryMax = kNoReading, shortTermMax = kNoReading;
    int measuredSlots = 0;                           // 100 ms slots in the measurement
    std::array<std::atomic<float>, kMaxCh> peaks{};  // true peak per channel since the editor last took it

    // history graph: 360 steps of momentary energy and of momentary M-weighted power (sums and their count), the
    // newest step
    std::array<double, kSteps> stepEnergy{}, stepLeqm{}, stepCount{};
    int newestStep = -1;
    long long historyCount = 0;  // measured slots so far

    long long firstSlot = 0, lastSlot = -1;  // the measured slots; lastSlot < firstSlot: nothing measured yet

    // Leq(m) after ISO 21727 over the whole measurement (dB, -200: none), for cinema trailers and ads (2026-12-18,
    // Bernd's wish). It counts every measured slot, silence included: ISO 21727 averages the whole programme without a
    // gate. Measured on the same 100 ms slots as the loudness, so in Timecode mode a part played again replaces its
    // old values here too. See LeqM.h.
    double leqm = kNoReading;

    // The same M-weighted level over the windows of momentary (400 ms) and short-term (3 s), the highest of both, and
    // over the parts found to be dialog.
    // 2026-12-25 (Bernd: "with the trailer target Binocular shows LUFS instead of Leq(m) values"): until then only the
    // value of the whole measurement existed, so every live number of a cinema target was still LUFS. ISO 21727 knows
    // no such windows; they are those of BS.1770, so the meters move the way one knows them.
    double momentaryLeqm = kNoReading, shortTermLeqm = kNoReading, dialogLeqm = kNoReading;
    double momentaryLeqmMax = kNoReading, shortTermLeqmMax = kNoReading;
};

}  // namespace bn
