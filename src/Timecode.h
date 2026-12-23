// =====================================================================================================================
//  Binocular - Timecode.h
//
//  Times as text: timecode in all frame rates (29.97 drop frame included) and plain h:mm:ss. Plain C++, no JUCE: the
//  window, the spec check and the report use the same code.
//
//  Why a file of its own (2026-12-23, Bernd's wish to tidy up the code): the drop-frame counting stood in the window
//  and again in the spec check. The timecode on screen and the one in the report must never differ.
// =====================================================================================================================

#pragma once

#include <string>

namespace bn {

// seconds from the project start as timecode.
//   fps    index of the frame rate (Params.h, pFps): 23.976, 24, 25, 29.97 DF, 29.97, 30
//   start  index of the start hour (pTcStart): 00, 01 or 10
std::string timecode(double seconds, int fps, int start);

std::string clockTime(long long seconds);  // h:mm:ss

// A slot of the loudness measurement as the user reads it: in Timecode mode the slots are the DAW position, so they
// become timecode; otherwise they count the measured time, shown as h:mm:ss.
std::string slotTime(long long slot, int measureMode, int fps, int start);

}  // namespace bn
