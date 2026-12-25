// =====================================================================================================================
//  Binocular - Verdict.h
//
//  The loudness verdict in words: is the mix on target, is the true peak fine, how wide is the loudness range. The
//  readings strip, the loudness page and the status line all show parts of the same verdict.
//
//  It words what the user should do ("turn down 1.2 dB"); the row-by-row check against the spec, which the traffic
//  light and the report use, is SpecCheck.h.
//
//  Why apart from the window (2026-12-23, Bernd's wish for structured code): working out a verdict and drawing it are
//  two things. Before, the loudness page worked out parts of it a second time.
// =====================================================================================================================

#pragma once

#include "Analyzer.h"
#include "Look.h"
#include "Targets.h"

namespace bn {

struct Verdict {
    // one judged reading: the full sentence (status line), a few words under the number (true peak and
    // range only: the loudness has head and distance below), and the color
    struct Line {
        juce::String sentence, note;
        juce::uint32 colour = 0;
    };

    Line loudness, truePeak, range;

    juce::String head;      // "On target", "Too loud" ...
    juce::String distance;  // "+0.3 LU" from the target, for cinema "-8.6 dB" to the limit, or why there is none yet
    bool onDialog = false;  // the target judges the dialog, and enough dialog was found
};

// live: the meter measures right now; waitsForPlay: it only measures while the DAW plays (Playback, Timecode)
Verdict judge(const Analyzer& an, const Target& target, const Theme& th, bool live, bool waitsForPlay);

}  // namespace bn
