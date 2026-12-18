// =====================================================================================================================
//  Binocular - Targets.h
//
//  The loudness targets (delivery specs) in one table, shared by the window, the spec check and the loudness report.
//
//  Why a file of its own (2026-12-16, Bernd's wish for target profiles with a pass/fail light and a loudness report):
//  the table used to live in PluginEditor.cpp. The report (Report.cpp) and the spec check (SpecCheck.cpp) need the
//  same values, and both are plain C++ without JUCE so the tests can check them. A copy of the table in each file was
//  rejected: two tables drift apart, and a report must judge exactly as the window does.
// =====================================================================================================================

#pragma once

namespace bn {

// One delivery spec. The parameter value (pTarget) is the index into kTargets; new targets are added at the end, so
// a project saved with an earlier version keeps its target.
struct Target {
    const char* name;
    double lufs, tol;  // target loudness and the tolerance around it (LU)
    int peak;          // true peak limit, dBTP
    bool dialog;       // judged on the dialog-gated value (once enough dialog is found)
    bool streaming;    // a music service that turns loud masters down, rather than rejecting them
    bool film;         // a film / series spec: a wider loudness range is normal
    double maxShort;   // the highest short-term loudness allowed (LUFS); 0: the spec sets none
    bool shortForm;    // short-form (ads, promos, trailers): the loudness range does not apply
    const char* note;  // the values in one line, for the status line ("\xc2\xb1" is "±", "\xc2\xb7" is "·")
};

inline constexpr int kNumTargets = 11;

// a table: one target per row (clang-format leaves it alone)
//
// EBU R128 s1 (index 10, 2026-12-16, Bernd's wish for target profiles): the values are from EBU R 128 s1 v3 (August
// 2020): programme loudness -23.0 LUFS, short-term loudness at most -18.0 LUFS, true peak at most -1 dBTP; for
// short-form the loudness range does not apply. The tolerance is the ±0.2 LU that s1 allows for file-based QC (the
// R128 row keeps its ±0.5, it was not changed). A "Cinema" row was not added: cinema measures in Leq(m), not LUFS,
// and there is no LUFS value for it that would not be made up (see the thread of 2026-12-16).
// 2026-12-18: Bernd decided to leave the cinema profile out for now (no LUFS spec for cinema; trailers are measured
// in Leq(m), TASA 85 dB). A Leq(m) measurement after ISO 21727 would be a separate step.
// clang-format off
inline constexpr Target kTargets[kNumTargets] = {
    { "EBU R128",           -23, 0.5, -1, false, false, false, 0, false, "-23 LUFS \xc2\xb1" "0.5 LU  \xc2\xb7  true peak -1 dBTP" },
    { "Netflix",            -27, 2,   -2, true,  false, true,  0, false, "-27 LKFS dialog-gated \xc2\xb1" "2 LU  \xc2\xb7  true peak -2 dBTP" },
    { "Spotify",            -14, 1,   -1, false, true,  false, 0, false, "Plays at -14 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "YouTube",            -14, 1,   -1, false, true,  false, 0, false, "Plays at -14 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Apple Music",        -16, 1,   -1, false, true,  false, 0, false, "Plays at -16 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Tidal",              -14, 1,   -1, false, true,  false, 0, false, "Plays at -14 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Amazon Prime Video", -24, 2,   -2, true,  false, true,  0, false, "-24 LKFS dialog-gated \xc2\xb1" "2 LU (ATSC A/85)  \xc2\xb7  true peak -2 dBTP" },
    { "ATSC A/85",          -24, 2,   -2, true,  false, false, 0, false, "-24 LKFS \xc2\xb1" "2 LU, dialog for long-form  \xc2\xb7  true peak -2 dBTP" },
    { "ARIB TR-B32",        -24, 1,   -1, false, false, false, 0, false, "Japan: -24 LKFS \xc2\xb1" "1 LU  \xc2\xb7  true peak -1 dBTP" },
    { "OP-59",              -24, 1,   -2, false, false, false, 0, false, "Australia: -24 LKFS \xc2\xb1" "1 LU  \xc2\xb7  true peak -2 dBTP" },
    { "EBU R128 s1 (ads)",  -23, 0.2, -1, false, false, false, -18, true, "Short-form: -23 LUFS \xc2\xb1" "0.2 LU  \xc2\xb7  short-term max -18 LUFS  \xc2\xb7  true peak -1 dBTP" },
};

// the order in the Target list: broadcast (with the short-form spec right after R128), film and series, music
// streaming. The group titles start at the entries kTargetGroupStart names.
inline constexpr int kTargetOrder[kNumTargets] = { 0, 10, 7, 8, 9, 1, 6, 2, 3, 4, 5 };
inline constexpr int kTargetGroupStart[3] = { 0, 5, 7 };
// clang-format on

// the target of a parameter value, clamped to the table
inline const Target& targetAt(double paramValue) {
    int i = (int)(paramValue + 0.5);
    i = i < 0 ? 0 : i >= kNumTargets ? kNumTargets - 1 : i;
    return kTargets[i];
}

}  // namespace bn
