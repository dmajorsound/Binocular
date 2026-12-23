// =====================================================================================================================
//  Binocular - tests/layout.cpp
//
//  Checks the speaker maps of Layout.h: which channel layouts Binocular takes as 5.1 or 7.1, and for 7.1 where each
//  speaker lands. Added 2026-12-16 with the 7.1 support: hosts name the four surrounds of 7.1 differently, and a wrong
//  map would not crash anything, it would only measure wrong (a rear weighted as a side, a side drawn behind). Exits
//  with 1 if anything fails. The GitHub build runs it (cmake -DBN_LAYOUT_TEST=ON, target BinocularLayoutTest).
// =====================================================================================================================

#include "Layout.h"
#include <cstdio>

using T = juce::AudioChannelSet;

static int fails = 0;

static void check(const char* name, bool ok) {
    if (!ok)
        fails++;
    std::printf("  %-60s %s\n", name, ok ? "ok" : "FAIL");
}

// the 7.1 map of a set must name these channel types for L, R, C, LFE, Lss, Rss, Lrs, Rrs
static void checkMap(const char* name, const juce::AudioChannelSet& s, const T::ChannelType (&want)[8]) {
    int idx[8];
    bool ok = bn::sevenPointOneMap(s, idx);
    for (int c = 0; ok && c < 8; c++)
        ok = s.getTypeOfChannel(idx[c]) == want[c];
    check(name, ok);
}

int main() {
    std::printf("Channel layouts\n");
    check("stereo is neither 5.1 nor 7.1", !bn::isFivePointOne(T::stereo()) && !bn::isSevenPointOne(T::stereo()));
    check("5.1 (JUCE create5point1) is 5.1", bn::isFivePointOne(T::create5point1()));
    check("5.1 with side surrounds is 5.1",
          bn::isFivePointOne(juce::AudioChannelSet::channelSetWithChannels(
              {T::left, T::right, T::centre, T::LFE, T::leftSurroundSide, T::rightSurroundSide})));
    // added 2026-12-23, when the 5.1 map moved to Layout.h from the processor
    {
        const auto s = T::create5point1();
        int idx[6];
        const T::ChannelType want[6] = {T::left, T::right, T::centre, T::LFE, T::leftSurround, T::rightSurround};
        bool ok = bn::fivePointOneMap(s, idx);
        for (int c = 0; ok && c < 6; c++)
            ok = s.getTypeOfChannel(idx[c]) == want[c];
        check("5.1: every speaker in its place", ok);
        check("5.0 plus a height speaker is not 5.1",
              !bn::isFivePointOne(T::channelSetWithChannels(
                  {T::left, T::right, T::centre, T::leftSurround, T::rightSurround, T::topMiddle})));
    }
    check("5.1 is not 7.1", !bn::isSevenPointOne(T::create5point1()));

    // JUCE's 7.1 = VST3 7.1 Cine/Music in Nuendo, Reaper, AU "7.1 Surround": sides + rears
    checkMap("7.1 (JUCE create7point1): sides, rears", T::create7point1(),
             {T::left, T::right, T::centre, T::LFE, T::leftSurroundSide, T::rightSurroundSide, T::leftSurroundRear,
              T::rightSurroundRear});
    // Cubase / Nuendo "7.1 Music" as VST3 sends it: Ls Rs (behind) + Sl Sr (side)
    checkMap(
        "7.1 with Ls/Rs + side pair: Ls/Rs become the rears",
        juce::AudioChannelSet::channelSetWithChannels({T::left, T::right, T::centre, T::LFE, T::leftSurround,
                                                       T::rightSurround, T::leftSurroundSide, T::rightSurroundSide}),
        {T::left, T::right, T::centre, T::LFE, T::leftSurroundSide, T::rightSurroundSide, T::leftSurround,
         T::rightSurround});
    // a host with Ls/Rs + rear pair: Ls/Rs become the sides
    checkMap(
        "7.1 with Ls/Rs + rear pair: Ls/Rs become the sides",
        juce::AudioChannelSet::channelSetWithChannels({T::left, T::right, T::centre, T::LFE, T::leftSurround,
                                                       T::rightSurround, T::leftSurroundRear, T::rightSurroundRear}),
        {T::left, T::right, T::centre, T::LFE, T::leftSurround, T::rightSurround, T::leftSurroundRear,
         T::rightSurroundRear});
    check("7.1 SDDS (Lc / Rc) is not taken as 7.1", !bn::isSevenPointOne(T::create7point1SDDS()));
    check("7.0 (no LFE) is not taken as 7.1", !bn::isSevenPointOne(T::create7point0()));
    check("8 discrete channels are not taken as 7.1", !bn::isSevenPointOne(T::discreteChannels(8)));
    check("7.1.2 (10 channels) is not taken as 7.1", !bn::isSevenPointOne(T::create7point1point2()));

    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
