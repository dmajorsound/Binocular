// =====================================================================================================================
//  Binocular - Params.h
//
//  Every parameter the host sees, in one table. The IDs ("s1" ... "s24") and the ranges never change, so projects and
//  automation saved with earlier versions load unchanged:
//    - a new parameter is always added at the end, with the next free number
//    - a removed parameter keeps its number (it is skipped when an old project is loaded), see pInputRemoved
//    - a choice keeps the order of its entries; new entries go at the end (see the loudness targets)
// =====================================================================================================================

#pragma once

namespace bn {

// one row of the table
struct ParamInfo {
    int number;                // 1-based, also the ID "s<number>"
    const char* name;          // as the host shows it
    double lo, hi, step, def;  // range, step and default, in the parameter's own units
    const char* choices;       // "a|b|c" for a choice (the value is the index), nullptr for a plain value
};

// the parameter numbers (= the number in the ID "s<number>")
enum Param {
    pBands = 1,     // band count (index into 4 .. 256)
    pSelectivity,   // band width, %
    pAveraging,     // ms
    pInputRemoved,  // 4: the sidechain switch, removed in 1.3 (the number stays taken)
    pHold,          // held lows: off, 3 s, infinite
    pFreeze,        // the meter keeps its picture
    pTheme,         // dark, light
    pView,          // correlation, mono loss, goniometer, loudness
    pRange,         // mono loss scale
    pTarget,        // loudness target (delivery spec)
    pMeasure,       // loudness: always, while playing, by timecode
    pSpan,          // loudness history span
    pPair,          // 5.1: what the band pages compared; no longer used, kept so saved projects load
    pDownmix,       // 5.1 downmix: ITU-R BS.775, Modern, Manual
    pDmxCentre,     // manual downmix gains, dB
    pDmxSurround,
    pDmxLfe,      // -40 = off
    pFps,         // timecode frame rate
    pTcStart,     // timecode start hour
    pColors,      // standard or colorblind-safe
    pMeterOrder,  // 5.1 channel meters: ITU or film order
    pLoudZoom,    // loudness scale zoom
    pShowGraph,   // loudness page: show the history graph
    pShowMeters   // loudness page: show the meters
};

// a table: one parameter per row, the columns lined up (clang-format leaves it alone)
// clang-format off
inline constexpr ParamInfo kParams[] = {
    //  number         name                       lo    hi    step  def   choices
    { pBands,        "Bands",                   0,    9,    1,    7,    "4|8|12|16|24|32|48|64|128|256" },
    { pSelectivity,  "Selectivity (%)",         0,    100,  0.1,  50,   nullptr },
    { pAveraging,    "Averaging (ms)",          10,   5000, 1,    300,  nullptr },
    { pHold,         "Hold",                    0,    2,    1,    1,    "Off|3 s|Infinite" },
    { pFreeze,       "Freeze",                  0,    1,    1,    0,    "Off|On" },
    { pTheme,        "Theme",                   0,    1,    1,    0,    "Dark|Light" },
    { pView,         "View",                    0,    3,    1,    0,    "Correlation|Mono loss|Goniometer|Loudness" },
    { pRange,        "Range",                   0,    2,    1,    1,    "24 dB|48 dB|96 dB" },
    { pTarget,       "Loudness target",         0,    9,    1,    0,    "EBU R128|Netflix|Spotify|YouTube|Apple Music|Tidal|Amazon Prime Video|ATSC A/85|ARIB TR-B32|OP-59" },
    { pMeasure,      "Measure",                 0,    2,    1,    1,    "Always|Playback|Timecode" },
    { pSpan,         "History span",            0,    6,    1,    1,    "1 min|5 min|15 min|30 min|1 h|2 h|5 h" },
    { pPair,         "5.1 compare",             0,    2,    1,    2,    "Front|Surround|Downmix" },  // no longer used, kept so saved projects load
    { pDownmix,      "Downmix",                 0,    2,    1,    0,    "ITU-R BS.775|Modern|Manual" },
    { pDmxCentre,    "Downmix centre (dB)",     -24,  3,    0.5,  -3,   nullptr },
    { pDmxSurround,  "Downmix surround (dB)",   -24,  0,    0.5,  -3,   nullptr },
    { pDmxLfe,       "Downmix LFE (dB)",        -40,  10,   0.5,  -40,  nullptr },  // -40 = off
    { pFps,          "Timecode rate",           0,    5,    1,    2,    "23.976|24|25|29.97 DF|29.97|30" },
    { pTcStart,      "Timecode start",          0,    2,    1,    0,    "00:00:00:00|01:00:00:00|10:00:00:00" },
    { pColors,       "Colors",                  0,    1,    1,    0,    "Standard|Colorblind-safe" },
    { pMeterOrder,   "5.1 meter order",         0,    1,    1,    0,    "ITU|Film" },
    { pLoudZoom,     "Loudness zoom",           0,    4,    1,    3,    "12 LU|18 LU|24 LU|32 LU|48 LU" },
    { pShowGraph,    "Loudness graph",          0,    1,    1,    1,    "Hidden|Shown" },
    { pShowMeters,   "Loudness meters",         0,    1,    1,    1,    "Hidden|Shown" },
};
// clang-format on

inline constexpr int kNumParams = (int)(sizeof(kParams) / sizeof(kParams[0]));

}  // namespace bn
