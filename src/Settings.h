// =====================================================================================================================
//  Binocular - Settings.h
//
//  What the measuring needs to know for one block of audio: the settings, and where the DAW is.
// =====================================================================================================================

#pragma once

namespace bn {

// ---------------------------------------------------------------------------------------------------------------------
//  The settings of one block, read from the parameters by the processor before every block.
// ---------------------------------------------------------------------------------------------------------------------
struct Settings {
    int bandsIndex = 7;       // 0..9: 4, 8, 12, 16, 24, 32, 48, 64, 128, 256 bands
    double selectivity = 50;  // %
    double averagingMs = 300;
    int hold = 1;         // 0 off, 1 three seconds, 2 infinite
    bool frozen = false;  // switched off: the meter keeps its last picture
    int measure = 1;      // loudness: 0 always, 1 while the DAW plays, 2 by timecode
    int span = 1;         // history: 0..6 = 1, 5, 15, 30 min, 1, 2, 5 h
    double dmxCentre = 0.70710678, dmxSurround = 0.70710678, dmxLfe = 0;  // downmix gains (linear)
    bool surround = false;  // the track is 5.1 or 7.1: channels come as L, R, C, LFE, Ls, Rs (+ Lrs, Rrs in 7.1)
    // 7.1 (2026-12-16, Bernd's wish: film mixes are often 7.1): the track is 7.1, channels come as
    // L, R, C, LFE, Lss, Rss, Lrs, Rrs (sides in slots 4 / 5 where 5.1 has its surrounds, the rears added at 6 / 7).
    // Why an extra flag and not a channel count instead of 'surround': everything that is true for 5.1 (downmix,
    // vectorscope, the centre-weighted dialog mix) stays true for 7.1, so 'surround' keeps meaning "not stereo" and
    // the code that only 7.1 needs asks for this flag. Rejected: a separate 7.1 code path (twice the code to keep
    // right).
    bool sevenOne = false;
    bool leqLfe = true;  // Leq(m): the LFE counts (ISO 21727 Table 2), 2026-12-18, Bernd confirmed the same day
    int pair = 0;        // 5.1: what the band pages compare: 0 front (L / R), 1 surround (Ls / Rs), 2 the stereo
                         // downmix (Lo / Ro with the gains above). The plug-in always uses 2 (5.1 as a whole);
                         // 0 and 1 stay for the tests.

    // the number of channels that come in: 2, 6 (5.1) or 8 (7.1)
    int channels() const { return surround ? (sevenOne ? 8 : 6) : 2; }
};

// where the DAW is, for "measure while playing" and the timecode
struct Transport {
    bool playing = false;  // playing or recording
    double position = 0;   // seconds from the project start
};

}  // namespace bn
