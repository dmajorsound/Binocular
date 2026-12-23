// =====================================================================================================================
//  Binocular - Timecode.cpp
//
//  Times as text (see Timecode.h).
// =====================================================================================================================

#include "Timecode.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace bn {

std::string timecode(double seconds, int fps, int start) {
    static constexpr double rate[6] = {24000.0 / 1001, 24, 25, 30000.0 / 1001, 30000.0 / 1001, 30};
    static constexpr int base[6] = {24, 24, 25, 30, 30, 30};
    static constexpr int startHour[3] = {0, 1, 10};
    constexpr int kDropFrame = 3;
    fps = std::clamp(fps, 0, 5);

    long long f = (long long)std::floor(std::fabs(seconds) * rate[fps] + 0.0001);
    if (fps == kDropFrame) {  // frame numbers 0 and 1 are skipped every minute except every tenth
        const long long d = f / 17982, m = f % 17982;
        f += 18 * d + (m > 1 ? 2 * ((m - 2) / 1798) : 0);
    }
    const int b = base[fps];
    const int hours = (int)(f / (3600LL * b)) + startHour[std::clamp(start, 0, 2)];
    char text[48];
    std::snprintf(text, sizeof text, fps == kDropFrame ? "%s%02d:%02d:%02d;%02d" : "%s%02d:%02d:%02d:%02d",
                  seconds < 0 ? "-" : "", hours % 24, (int)(f / (60LL * b) % 60), (int)(f / b % 60), (int)(f % b));
    return text;
}

std::string clockTime(long long seconds) {
    char text[48];
    std::snprintf(text, sizeof text, "%lld:%02lld:%02lld", seconds / 3600, seconds / 60 % 60, seconds % 60);
    return text;
}

std::string slotTime(long long slot, int measureMode, int fps, int start) {
    return measureMode == 2 ? timecode(slot / 10.0, fps, start) : clockTime(std::max(0LL, slot / 10));
}

}  // namespace bn
