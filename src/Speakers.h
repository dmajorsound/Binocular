// =====================================================================================================================
//  Binocular - Speakers.h
//
//  The speakers of 5.1 and 7.1 in Binocular's channel order: their names, their angles, their order on screen, and the
//  LFE's place. Measuring (vectorscope) and window (its picture, the peak meters) use the same table.
//
//  Channel order: 5.1 = L, R, C, LFE, Ls, Rs    7.1 = L, R, C, LFE, Lss, Rss, Lrs, Rrs
//
//  Why one table (2026-12-23, Bernd's wish to tidy up the code): the angles stood in the analyzer and again in the
//  window, with a note that they must match. Now the trace always points at the speaker it should.
// =====================================================================================================================

#pragma once

namespace bn {

inline constexpr int kLfe = 3;  // the LFE's channel: it has no direction and does not count for the loudness

struct SpeakerSet {
    int channels;
    const char* const* names;  // per channel, as short as the meters need them
    const double* angles;      // per channel, radians, 0 = straight ahead, positive = to the right (LFE: unused)
    int onCircle;              // how many speakers have a direction ...
    const int* circle;         // ... and their channels, clockwise from L
    const int* filmOrder;      // the channels in film order
};

namespace speakers {

// 5.1 after ITU-R BS.775: L -30, R +30, C 0, Ls -110, Rs +110 degrees
inline constexpr const char* names51[6] = {"L", "R", "C", "LF", "Ls", "Rs"};
inline constexpr double angles51[6] = {-0.5236, 0.5236, 0.0, 0.0, -1.9199, 1.9199};
inline constexpr int circle51[5] = {0, 2, 1, 5, 4};   // L C R Rs Ls
inline constexpr int film51[6] = {0, 2, 1, 4, 5, 3};  // L C R Ls Rs LFE

// 7.1 after ITU-R BS.2051 system I (2026-12-16): L -30, R +30, C 0, Lss -90, Rss +90, Lrs -135, Rrs +135 degrees
inline constexpr const char* names71[8] = {"L", "R", "C", "LF", "Lss", "Rss", "Lrs", "Rrs"};
inline constexpr double angles71[8] = {-0.5236, 0.5236, 0.0, 0.0, -1.5708, 1.5708, -2.3562, 2.3562};
inline constexpr int circle71[7] = {0, 2, 1, 5, 7, 6, 4};   // L C R Rss Rrs Lrs Lss
inline constexpr int film71[8] = {0, 2, 1, 4, 5, 6, 7, 3};  // L C R Lss Rss Lrs Rrs LFE (Pro Tools' film order)

inline constexpr SpeakerSet set51 = {6, names51, angles51, 5, circle51, film51};
inline constexpr SpeakerSet set71 = {8, names71, angles71, 7, circle71, film71};

}  // namespace speakers

// the speakers of a track with this many channels (8: 7.1, otherwise 5.1; stereo uses the first two names)
inline const SpeakerSet& speakerSet(int channels) {
    return channels == 8 ? speakers::set71 : speakers::set51;
}

}  // namespace bn
