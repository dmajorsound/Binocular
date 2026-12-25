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
    double leqMax;     // cinema: the highest Leq(m) allowed (dB, ISO 21727); 0: not a cinema spec, judged in LUFS

    // cinema (2026-12-25): one question for "is it measured in Leq(m)", asked in many places
    bool cinema() const { return leqMax != 0; }

    const char* note;  // the values in one line, for the status line ("\xc2\xb1" is "±", "\xc2\xb7" is "·")
};

inline constexpr int kNumTargets = 13;

// a table: one target per row (clang-format leaves it alone)
//
// EBU R128 s1 (index 10, 2026-12-16, Bernd's wish for target profiles): the values are from EBU R 128 s1 v3 (August
// 2020): programme loudness -23.0 LUFS, short-term loudness at most -18.0 LUFS, true peak at most -1 dBTP; for
// short-form the loudness range does not apply. The tolerance is the ±0.2 LU that s1 allows for file-based QC (the
// R128 row keeps its ±0.5, it was not changed). A "Cinema" row was not added: cinema measures in Leq(m), not LUFS,
// and there is no LUFS value for it that would not be made up (see the thread of 2026-12-16).
// 2026-12-18: Bernd first decided to leave the cinema profile out (no LUFS spec for cinema), then asked the same day
// for a Leq(m) metering method for cinema trailers. So cinema came back as two targets judged on Leq(m) (LeqM.h), not
// on LUFS:
//   - Cinema trailer (TASA): at most 85 dB Leq(m), the limit of the Trailer Audio Standards Association
//   - Cinema ad (SAWA): at most 82 dB Leq(m), as two practice sources give it (DCP-Maker, Knut Erik Evensen); the
//     text of ISO 21727 itself states no limit for ads, so the status line says "SAWA practice"
// They have no LUFS target (0 in the table). Before 2026-12-25 a -23 stood there to place the graph's scale; since then
// the whole loudness page works in Leq(m) for them (ShownLoudness.h). The true peak "limit" of 0 dBTP is not a cinema
// rule either: TASA sets none, so it only marks peaks over full scale (inter-sample clipping).
// clang-format off
inline constexpr Target kTargets[kNumTargets] = {
    { "EBU R128",           -23, 0.5, -1, false, false, false, 0, false, 0, "-23 LUFS \xc2\xb1" "0.5 LU  \xc2\xb7  true peak -1 dBTP" },
    { "Netflix",            -27, 2,   -2, true,  false, true,  0, false, 0, "-27 LKFS dialog-gated \xc2\xb1" "2 LU  \xc2\xb7  true peak -2 dBTP" },
    { "Spotify",            -14, 1,   -1, false, true,  false, 0, false, 0, "Plays at -14 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "YouTube",            -14, 1,   -1, false, true,  false, 0, false, 0, "Plays at -14 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Apple Music",        -16, 1,   -1, false, true,  false, 0, false, 0, "Plays at -16 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Tidal",              -14, 1,   -1, false, true,  false, 0, false, 0, "Plays at -14 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Amazon Prime Video", -24, 2,   -2, true,  false, true,  0, false, 0, "-24 LKFS dialog-gated \xc2\xb1" "2 LU (ATSC A/85)  \xc2\xb7  true peak -2 dBTP" },
    { "ATSC A/85",          -24, 2,   -2, true,  false, false, 0, false, 0, "-24 LKFS \xc2\xb1" "2 LU, dialog for long-form  \xc2\xb7  true peak -2 dBTP" },
    { "ARIB TR-B32",        -24, 1,   -1, false, false, false, 0, false, 0, "Japan: -24 LKFS \xc2\xb1" "1 LU  \xc2\xb7  true peak -1 dBTP" },
    { "OP-59",              -24, 1,   -2, false, false, false, 0, false, 0, "Australia: -24 LKFS \xc2\xb1" "1 LU  \xc2\xb7  true peak -2 dBTP" },
    { "EBU R128 s1 (ads)",  -23, 0.2, -1, false, false, false, -18, true, 0, "Short-form: -23 LUFS \xc2\xb1" "0.2 LU  \xc2\xb7  short-term max -18 LUFS  \xc2\xb7  true peak -1 dBTP" },
    { "Cinema trailer (TASA)", 0, 0, 0, false, false, true, 0, true, 85, "Trailers: at most 85 dB Leq(m) (TASA, ISO 21727 M-weighting)" },
    { "Cinema ad (SAWA)",   0, 0, 0, false, false, true, 0, true, 82, "Cinema ads: at most 82 dB Leq(m) (SAWA practice, ISO 21727 M-weighting)" },
};

// the order in the Target list: broadcast (with the short-form spec right after R128), film, series and cinema, music
// streaming. The group titles start at the entries kTargetGroupStart names.
inline constexpr int kTargetOrder[kNumTargets] = { 0, 10, 7, 8, 9, 1, 6, 11, 12, 2, 3, 4, 5 };
inline constexpr int kTargetGroupStart[3] = { 0, 5, 9 };
// clang-format on

// the target of a parameter value, clamped to the table
inline const Target& targetAt(double paramValue) {
    int i = (int)(paramValue + 0.5);
    i = i < 0 ? 0 : i >= kNumTargets ? kNumTargets - 1 : i;
    return kTargets[i];
}

}  // namespace bn
