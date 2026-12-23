// =====================================================================================================================
//  Binocular - LeqM.cpp
//
//  Leq(m) after ISO 21727: the M-weighting filter (ITU-R 468, 0 dB at 2 kHz) at 8 times the sample rate, the channel
//  weights and the dB scale. See LeqM.h for why and how (2026-12-18, Bernd's wish for Leq(m) for cinema trailers).
// =====================================================================================================================

#include "LeqM.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include "Speakers.h"

namespace bn {

namespace {

constexpr double kPi = 3.14159265358979323846;

// The analog ITU-R 468 response in its closed form: |H(f)| = 1.246332637532143e-4 f / |D(jf)|, f in Hz, with
//   D(p) = 4.737338981378384e-24 p^6 + 1.306612257412824e-19 p^5 + 2.04382833606125e-15 p^4
//        + 2.118150887518656e-11 p^3 + 1.363894795463638e-07 p^2 + 5.559488023498642e-04 p + 1
// and 468 dB = 18.2 + 20 log10 |H|. The six roots of D (in Hz, found once with numpy.roots and checked against every
// row of ISO 21727 Table 1 within 0.1 dB, 2026-12-18) are the poles below: two complex pairs and two real poles.
constexpr double kPair1Re = -2983.15996965, kPair1Im = 9940.84262596;
constexpr double kPair2Re = -3758.52916858, kPair2Im = 5790.04236711;
constexpr double kReal1 = -9975.06304168, kReal2 = -4122.70207373;

}  // namespace

// The three sections (s: the analog variable in rad/s), each turned digital with the bilinear transform at the
// oversampled rate, then one gain that puts 2 kHz at exactly 0 dB (the definition of the M curve). The upsampler: a
// Kaiser-windowed sinc cut at the old Nyquist, 16 taps per phase, each phase scaled to a gain of 1.
void LeqM::prepare(double sampleRate, int nch, bool countLfe) {
    rate = sampleRate;
    channels = nch;

    // ---- channel weights, ISO 21727 Table 2: fronts 85 dB (weight 1), surrounds 82 dB (-3 dB, weight 0.5); in 7.1
    // (merged 2026-12-18 with the 7.1 work) all four surrounds, sides and rears alike, as each is set to 82 dB; the
    // subwoofer 85 dB. Layouts: 2 = L R; 6 = L R C LFE Ls Rs; 8 = L R C LFE and four surrounds.
    weight.fill(1.0);
    if (channels >= 6) {
        weight[kLfe] = countLfe ? 1.0 : 0.0;
        for (int c = 4; c < channels; c++)
            weight[(size_t)c] = std::pow(10.0, -3.0 / 10);
    }

    // ---- the M-weighting sections
    const double fo = rate * kOver, c2 = 2 * fo;  // bilinear: s = c2 (z - 1) / (z + 1)
    auto bilinear = [&](double n2, double n1, double n0, double d2, double d1, double d0) {
        Biquad q;
        const double a0 = d2 * c2 * c2 + d1 * c2 + d0;
        q.b0 = (n2 * c2 * c2 + n1 * c2 + n0) / a0;
        q.b1 = (2 * n0 - 2 * n2 * c2 * c2) / a0;
        q.b2 = (n2 * c2 * c2 - n1 * c2 + n0) / a0;
        q.a1 = (2 * d0 - 2 * d2 * c2 * c2) / a0;
        q.a2 = (d2 * c2 * c2 - d1 * c2 + d0) / a0;
        return q;
    };
    // Each pole's frequency is pre-warped (w -> c2 tan(w / c2)) with its damping kept, so every section turns at the
    // same frequency in the digital filter as in the analog one; without it 20 kHz read 1.7 dB low at 48 kHz.
    const double w = 2 * kPi;
    auto warp = [&](double wa) {
        return c2 * std::tan(wa / c2);
    };
    auto pair = [&](double re, double im, double& d1, double& d0) {  // (s - p)(s - p*) = s^2 + d1 s + d0
        const double w0 = w * std::hypot(re, im), zeta = -re / std::hypot(re, im), ww = warp(w0);
        d1 = 2 * zeta * ww;
        d0 = ww * ww;
    };
    double a1d1, a1d0, a2d1, a2d0;
    pair(kPair1Re, kPair1Im, a1d1, a1d0);
    pair(kPair2Re, kPair2Im, a2d1, a2d0);
    const double r1 = warp(-w * kReal1), r2 = warp(-w * kReal2);  // the real poles' frequencies, warped
    section[0] = bilinear(0, 1, 0, 1, a1d1, a1d0);                // s / (s - p1)(s - p1*): the zero at 0 Hz
    section[1] = bilinear(0, 0, 1, 1, a2d1, a2d0);
    section[2] = bilinear(0, 0, 1, 1, r1 + r2, r1 * r2);
    gain = 1;
    gain = std::pow(10.0, -responseDb(2000) / 20);

    // ---- the upsampler
    const int N = kOver * kTaps;
    const double beta = 7.0, center = (N - 1) / 2.0;
    Upsampler<kTaps, kOver>::Curve h{};
    for (int n = 0; n < N; n++) {
        const double t = (n - center) / kOver * 1.1;  // in input samples; never 0, the middle lies between two taps
        const double r = (n - center) / center;
        h[(size_t)n] =
            std::sin(kPi * t) / (kPi * t) * besselI0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / besselI0(beta);
    }
    upsampler.design(h, kOver);
    reset();
}

void LeqM::reset() {
    history.fill({});
    std::memset(z, 0, sizeof z);
}

// One sample of every channel: into the upsampler, the eight oversampled values through the three sections, squared,
// weighted by channel, summed. The mean of the eight is returned, so a sum over input samples stays a plain mean.
double LeqM::process(const double* x) {
    double points[kMaxChannels][kOver] = {};
    for (int c = 0; c < channels; c++) {
        auto& h = history[(size_t)c];
        h.push(x[c]);
        if (weight[(size_t)c] > 0)  // a channel that does not count stays silent
            upsampler.points(h, points[c]);
    }
    return channels == 8 ? filter<8>(points) : channels == 6 ? filter<6>(points) : filter<2>(points);
}

// Transposed direct form II. Section by section, with the memory of one section in local variables: that way the
// processor keeps it in its registers over all eight values.
template <int N>
double LeqM::filter(const double (&points)[kMaxChannels][kOver]) {
    double v[kOver][N];
    for (int p = 0; p < kOver; p++)
        for (int c = 0; c < N; c++)
            v[p][c] = points[c][p];

    for (int k = 0; k < kSections; k++) {
        const Biquad q = section[(size_t)k];
        double z1[N], z2[N];
        std::copy_n(z[k][0], N, z1);
        std::copy_n(z[k][1], N, z2);
        for (int p = 0; p < kOver; p++)
            for (int c = 0; c < N; c++) {
                const double in = v[p][c], y = q.b0 * in + z1[c];
                z1[c] = q.b1 * in - q.a1 * y + z2[c];
                z2[c] = q.b2 * in - q.a2 * y;
                v[p][c] = y;
            }
        std::copy_n(z1, N, z[k][0]);
        std::copy_n(z2, N, z[k][1]);
    }

    double sum = 0;
    for (int c = 0; c < N; c++) {
        double power = 0;
        for (int p = 0; p < kOver; p++) {
            const double y = v[p][c] * gain;
            power += y * y;
        }
        sum += weight[(size_t)c] * power / kOver;
    }
    return sum;
}

// the digital sections' gain at a frequency (without the upsampler), dB
double LeqM::responseDb(double hz) const {
    const std::complex<double> zi = std::polar(1.0, -2 * kPi * hz / (rate * kOver));  // z^-1
    std::complex<double> hTotal = gain;
    for (const auto& q : section)
        hTotal *= (q.b0 + q.b1 * zi + q.b2 * zi * zi) / (1.0 + q.a1 * zi + q.a2 * zi * zi);
    return 20 * std::log10(std::abs(hTotal));
}

double LeqM::toDb(double meanPower) {
    return meanPower > 0 ? 10 * std::log10(meanPower) + kOffsetDb : -200;
}

}  // namespace bn
