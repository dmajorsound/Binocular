// =====================================================================================================================
//  Binocular - KWeighting.cpp
//
//  The K-weighting of ITU-R BS.1770 (see KWeighting.h).
// =====================================================================================================================

#include "KWeighting.h"

#include <cmath>
#include <cstring>

namespace bn {

static constexpr double kPi = 3.141592653589793;

//   7.1 (2026-12-16, Bernd's wish): by the position table of BS.1770-4/-5 (table 4): +1.5 dB only for speakers between
//   60 and 120 degrees, so the side surrounds (90 degrees) get 1.41 and the rear surrounds (135..150 degrees) 1.0.
//   Rejected: 1.41 for all four surrounds, as some older meters do for 7.1. It is not what the standard says, and the
//   difference is small in a normal mix (a few tenths of an LU; up to +1.5 LU only if the rears alone play). If Bernd's
//   reference meter (Dolby Media Meter, Pro Tools) reads a 7.1 mix differently, this table is the place to compare.
static constexpr double kWeight[KWeighting::kMaxCh] = {1.0, 1.0, 1.0, 0.0, 1.41, 1.41, 1.0, 1.0};

// speaker angles for the vectorscope, radians, x to the right, 0 = straight ahead (the LFE has no direction)
//   5.1 after ITU-R BS.775: L -30, R +30, C 0, Ls -110, Rs +110 degrees

// The BS.1770 filters re-derived for any sample rate, as libebur128 does; at 48 kHz they are exactly the coefficients
// printed in the standard.
void KWeighting::prepare(double sampleRate) {
    // stage 1: high shelf, +4 dB above about 1.7 kHz (the head's effect on what we hear)
    double K = std::tan(kPi * 1681.974450955533 / sampleRate), Q = 0.7071752369554196;
    const double Vh = std::pow(10.0, 3.999843853973347 / 20), Vb = std::pow(Vh, 0.4996667741545416);
    double a0 = 1 + K / Q + K * K;
    sb0 = (Vh + Vb * K / Q + K * K) / a0;
    sb1 = 2 * (K * K - Vh) / a0;
    sb2 = (Vh - Vb * K / Q + K * K) / a0;
    sa1 = 2 * (K * K - 1) / a0;
    sa2 = (1 - K / Q + K * K) / a0;

    // stage 2: high-pass at about 38 Hz (RLB weighting)
    K = std::tan(kPi * 38.13547087613982 / sampleRate);
    Q = 0.5003270373253953;
    a0 = 1 + K / Q + K * K;
    ha1 = 2 * (K * K - 1) / a0;
    ha2 = (1 - K / Q + K * K) / a0;
}

void KWeighting::reset() {
    std::memset(z, 0, sizeof z);
}

// shelf, then high-pass (transposed direct form II)
template <int N>
double KWeighting::run(const double* x, double denormal) {
    double power[N];
    for (int c = 0; c < N; c++) {
        const double in = x[c] + denormal;
        const double y = sb0 * in + z[0][c];
        z[0][c] = sb1 * in - sa1 * y + z[1][c];
        z[1][c] = sb2 * in - sa2 * y;
        const double k = y + z[2][c];
        z[2][c] = -2 * y - ha1 * k + z[3][c];
        z[3][c] = y - ha2 * k;
        power[c] = kWeight[c] * k * k;
    }
    double sum = 0;
    for (int c = 0; c < N; c++)
        sum += power[c];
    return sum;
}

double KWeighting::process(const double* x, int channels, double denormal) {
    return channels == 8 ? run<8>(x, denormal) : channels == 6 ? run<6>(x, denormal) : run<2>(x, denormal);
}

}  // namespace bn
