// =====================================================================================================================
//  Binocular - EditorText.h
//
//  Readings as the window writes them: small functions that turn a number into text. One place, so the same reading
//  looks the same in the strip, in the display and in the status line.
// =====================================================================================================================

#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

namespace bn {

// characters that are not in ASCII: "...", " ± ", " · ", " – "
inline juce::String ellipsis() {
    return juce::String::fromUTF8("\xe2\x80\xa6");
}

inline juce::String plusMinus() {
    return juce::String::fromUTF8("\xc2\xb1");
}

inline juce::String middleDot() {
    return juce::String::fromUTF8("\xc2\xb7");
}

inline juce::String enDash() {
    return juce::String::fromUTF8("\xe2\x80\x93");
}

// a reading with one decimal ("-23.4")
inline juce::String oneDecimal(double v) {
    return juce::String(v, 1);
}

// a difference with its sign and one decimal ("+0.4", "-1.2")
inline juce::String signedDecimal(double v) {
    return juce::String(v >= 0 ? "+" : "") + oneDecimal(v);
}

// a correlation value with its sign and two decimals ("+0.85", "-0.30", "0.00")
inline juce::String signedValue(double v) {
    if (std::fabs(v) < 0.005)
        return "0.00";
    return (v > 0 ? "+" : "-") + juce::String(std::fabs(v), 2);
}

// a whole number, rounded ("12")
inline juce::String whole(double v) {
    return juce::String((int)std::floor(v + 0.5));
}

// a frequency as a person reads it: "63.0 Hz", "250 Hz", "2.50 kHz"
inline juce::String frequency(double f) {
    if (f < 100)
        return juce::String(f, 1) + " Hz";
    if (f < 1000)
        return whole(f) + " Hz";
    return juce::String(f / 1000, 2) + " kHz";
}

// a time offset: finer the smaller it is ("0.42 ms", "3.1 ms", "12 ms")
inline juce::String milliseconds(double ms) {
    return juce::String(ms, ms < 0.995 ? 2 : ms < 9.95 ? 1 : 0) + " ms";
}

// a duration as short as it gets: "2:05", from one hour on "1:02:05"
inline juce::String duration(int seconds) {
    if (seconds >= 3600)
        return juce::String::formatted("%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    return juce::String::formatted("%d:%02d", seconds / 60, seconds % 60);
}

// a version number of the update check (major * 10000 + minor * 100 + patch) as "1.6.0"
inline juce::String versionText(int version) {
    return juce::String(version / 10000) + "." + juce::String(version / 100 % 100) + "." + juce::String(version % 100);
}

// a number of things: "1 entry", "3 entries"
inline juce::String counted(int n, const char* one, const char* many) {
    return juce::String(n) + " " + (n == 1 ? one : many);
}

}  // namespace bn
