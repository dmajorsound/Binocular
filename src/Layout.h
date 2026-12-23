// =====================================================================================================================
//  Binocular - Layout.h
//
//  Which channel layouts Binocular understands, and where each speaker sits in the host's channels.
//  Moved here from PluginProcessor.cpp on 2026-12-16 (with the 7.1 support), so the speaker map can be tested on its
//  own (tests/layout.cpp) without a plug-in host: a wrong map would measure silently wrong, and no host is at hand in
//  the GitHub build. Needs only juce_audio_basics.
// =====================================================================================================================

#pragma once

#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace bn {

// A 5.1 set: L, R, C, LFE and two surrounds (rear or side; hosts name them differently). The result: the channel index
// of L, R, C, LFE, Ls, Rs, or nothing if the set is not 5.1. Hosts order them differently, too: some send
// L R C LFE Ls Rs, others L C R Ls Rs LFE.
inline bool fivePointOneMap(const juce::AudioChannelSet& s, int (&idx)[6]) {
    using T = juce::AudioChannelSet;
    if (s.size() != 6)
        return false;
    const auto at = [&](T::ChannelType t, T::ChannelType otherName) {
        const int i = s.getChannelIndexForType(t);
        return i >= 0 ? i : s.getChannelIndexForType(otherName);
    };
    const int m[6] = {at(T::left, T::left),
                      at(T::right, T::right),
                      at(T::centre, T::centre),
                      at(T::LFE, T::LFE),
                      at(T::leftSurround, T::leftSurroundSide),
                      at(T::rightSurround, T::rightSurroundSide)};
    if (std::any_of(m, m + 6, [](int i) { return i < 0; }))
        return false;
    std::copy(m, m + 6, idx);
    return true;
}

inline bool isFivePointOne(const juce::AudioChannelSet& s) {
    int idx[6];
    return fivePointOneMap(s, idx);
}

// A 7.1 set (2026-12-16, Bernd's wish): L, R, C, LFE and four surrounds, two at the sides and two behind.
// Hosts and formats name the four differently: JUCE's own 7.1 (and VST3, AU "7.1 Surround") has side + rear, Cubase /
// Nuendo's "7.1 Music" has Ls Rs (behind) + Sl Sr (side), some hosts surround + rear. So the side pair is the side
// type if there is one, else the plain surround; the rear pair the rear type if there is one, else the plain surround.
// The result: the channel index of L, R, C, LFE, Lss, Rss, Lrs, Rrs, or nothing if the set is not 7.1.
// Not 7.1 here: SDDS 7.1 (five front speakers, Lc / Rc) - a cinema format of the 1990s with no ITU weighting; rejected
// so a wrong speaker map never measures silently wrong.
inline bool sevenPointOneMap(const juce::AudioChannelSet& s, int (&idx)[8]) {
    using T = juce::AudioChannelSet;
    if (s.size() != 8)
        return false;
    auto at = [&](T::ChannelType t) {
        return s.getChannelIndexForType(t);
    };
    const int sideL = at(T::leftSurroundSide) >= 0 ? at(T::leftSurroundSide) : at(T::leftSurround);
    const int sideR = at(T::rightSurroundSide) >= 0 ? at(T::rightSurroundSide) : at(T::rightSurround);
    const int rearL = at(T::leftSurroundRear) >= 0   ? at(T::leftSurroundRear)
                      : at(T::leftSurroundSide) >= 0 ? at(T::leftSurround)
                                                     : -1;
    const int rearR = at(T::rightSurroundRear) >= 0   ? at(T::rightSurroundRear)
                      : at(T::rightSurroundSide) >= 0 ? at(T::rightSurround)
                                                      : -1;
    const int m[8] = {at(T::left), at(T::right), at(T::centre), at(T::LFE), sideL, sideR, rearL, rearR};
    for (int c = 0; c < 8; c++) {
        if (m[c] < 0)
            return false;
        for (int k = 0; k < c; k++)
            if (m[k] == m[c])
                return false;  // one channel twice: not a 7.1 set Binocular understands
        idx[c] = m[c];
    }
    return true;
}

inline bool isSevenPointOne(const juce::AudioChannelSet& s) {
    int idx[8];
    return sevenPointOneMap(s, idx);
}

}  // namespace bn
