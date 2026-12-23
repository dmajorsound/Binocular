// =====================================================================================================================
//  Binocular - DialogDetector.cpp
//
//  The dialog detector (see DialogDetector.h).
// =====================================================================================================================

#include "DialogDetector.h"

#include <algorithm>
#include <cmath>

namespace bn {

static constexpr double kPi = 3.141592653589793;
static constexpr double kTiny = 1e-24;           // guards against log(0) and division by 0
static constexpr size_t kMaxSlotSamples = 4096;  // room for one slot at ~8 kHz, never exceeded in practice

// the memory is reserved here, once, so the audio thread never allocates
DialogDetector::DialogDetector() {
    band8k.reserve(kMaxSlotSamples);
}

// a high-pass or low-pass (RBJ biquad, Q 0.707)
DialogDetector::Section DialogDetector::design(double hz, bool highPass, double sampleRate) {
    const double w0 = 2 * kPi * hz / sampleRate, al = std::sin(w0) / (2 * 0.7071), cs = std::cos(w0), a0 = 1 + al;
    Section s;
    if (highPass) {
        s.b0 = (1 + cs) / 2 / a0;
        s.b1 = -(1 + cs) / a0;
    } else {
        s.b0 = (1 - cs) / 2 / a0;
        s.b1 = (1 - cs) / a0;
    }
    s.b2 = s.b0;
    s.a1 = -2 * cs / a0;
    s.a2 = (1 - al) / a0;
    return s;
}

// band-pass 250 Hz .. 3.5 kHz, the band decimated to about 8 kHz, its level in sub-frames of 25 ms
void DialogDetector::prepare(double sr) {
    sampleRate = sr;
    highPass = design(250, true, sr);
    lowPass = design(3500, false, sr);
    decim = std::max(1, (int)std::lround(sr / 8000));
    subLen = std::max(1, (int)std::lround(0.025 * sr));
}

void DialogDetector::reset() {
    highPass.clear();
    lowPass.clear();
    bandSum = fullSum = decimAcc = subSum = 0;
    decimCount = subCount = subPos = subFilled = 0;
    band8k.clear();
    subDb.fill(-120);
    slots.fill({});
    slotPos = 0;
    hold = 0;
}

void DialogDetector::process(double mix, double denormal) {
    const double b = lowPass.process(highPass.process(mix, denormal), denormal);
    bandSum += b * b;
    fullSum += mix * mix;

    // decimated to about 8 kHz for the pitch search
    decimAcc += b;
    if (++decimCount >= decim) {
        if (band8k.size() < kMaxSlotSamples)
            band8k.push_back(decimAcc / decim);
        decimAcc = 0;
        decimCount = 0;
    }

    // the level per 25 ms sub-frame for the syllable rhythm
    subSum += b * b;
    if (++subCount >= subLen) {
        subDb[(size_t)subPos] = 10 * std::log10(subSum / subLen + 1e-20);
        subPos = (subPos + 1) % (int)subDb.size();
        subFilled++;
        subSum = 0;
        subCount = 0;
    }
}

// Is the slot that just ended dialog? All of these must hold:
//   - voiced: a pitch between 70 and 400 Hz (autocorrelation > 0.5) in at least 3 of the last 10 slots
//   - gliding: the pitch moves from slot to slot (speech intonation; held notes and chords stay put)
//   - in the speech band: on average at least 40 % of the energy between 250 Hz and 3.5 kHz
//   - syllables: the 25 ms levels of the last second move by at least 4.5 dB (standard deviation)
// A decision holds for half a second, so the gaps between words stay dialog.
// This is Binocular's own detector, not Dolby Dialogue Intelligence; for a delivery, check with Dolby's meter.
// Tested 2026-12-16 (Bernd's wish to validate it) with tests/dialogcheck.cpp on synthetic material: right on speech
// alone, in 5.1 / 7.1, quiet, reverberant, against chords, noise and singing. Known weaknesses, deliberately not
// tuned yet (a change moves every mix's reading and should first be checked on real mixes; docs/dialog-detector.md):
//   - a music bed 15 dB under the voice hides the syllable rhythm (the 4.5 dB movement): dialog over score is missed
//   - the decision lags about a second (the last second, plus the hold): after a hard cut to loud music, that music
//     still counts as dialog and pulls the dialog reading up
//   - a plucked melody passes all four tests (the glide test cannot tell a note step from a glide)
bool DialogDetector::finishSlot(long long samples) {
    const double bandDb = 10 * std::log10(bandSum / std::max<long long>(1, samples) + kTiny);
    double periodicity = 0;
    const double hz = pitch(periodicity);
    Slot& now = slots[(size_t)slotPos];
    now.voiced = periodicity > 0.5 && bandDb > -60;
    now.ratio = bandSum / (fullSum + kTiny);
    now.pitch = now.voiced ? hz : 0;
    slotPos = (slotPos + 1) % (int)slots.size();

    int voiced = 0;
    double ratioSum = 0;
    for (const auto& s : slots) {
        voiced += s.voiced ? 1 : 0;
        ratioSum += s.ratio;
    }
    const bool speech =
        voiced >= 3 && gliding() && ratioSum / slots.size() >= 0.4 && levelMovement() >= 4.5 && bandDb > -60;
    if (speech)
        hold = 0.5;
    else
        hold -= 0.1;

    // the next slot starts empty
    bandSum = fullSum = 0;
    band8k.clear();
    return speech || hold > 0;
}

// voicing: the strongest normalized autocorrelation at a pitch lag (70 .. 400 Hz)
double DialogDetector::pitch(double& periodicity) const {
    const int n = (int)band8k.size();
    const double rate = sampleRate / decim;
    const int lagMin = std::max(2, (int)(rate / 400)), lagMax = std::min(n / 2, (int)(rate / 70));
    int bestLag = 0;
    periodicity = 0;
    for (int lag = lagMin; lag <= lagMax; lag++) {
        double xy = 0, xx = 0, yy = 0;
        for (int i = 0; i + lag < n; i++) {
            const double a = band8k[(size_t)i], b = band8k[(size_t)(i + lag)];
            xy += a * b;
            xx += a * a;
            yy += b * b;
        }
        const double r = xx > 0 && yy > 0 ? xy / std::sqrt(xx * yy) : 0;
        if (r > periodicity) {
            periodicity = r;
            bestLag = lag;
        }
    }
    return bestLag > 0 ? rate / bestLag : 0;
}

// syllable rhythm: how much the 25 ms levels of the last second move (speech rises and falls, sustained music less),
// as their standard deviation. Levels more than 40 dB under the loudest count as 40 dB under: digital silence would
// rule otherwise.
double DialogDetector::levelMovement() const {
    const int n = std::min(subFilled, (int)subDb.size());
    if (n < 2)
        return 0;
    const double top = std::max(-200.0, *std::max_element(subDb.begin(), subDb.begin() + n));
    const auto level = [&](int k) {
        return std::max(subDb[(size_t)k], top - 40);
    };
    double mean = 0, var = 0;
    for (int k = 0; k < n; k++)
        mean += level(k);
    mean /= n;
    for (int k = 0; k < n; k++)
        var += (level(k) - mean) * (level(k) - mean);
    return std::sqrt(var / n);
}

// intonation: speech glides in pitch from slot to slot (on average more than 1 %), held notes and chords stay put
bool DialogDetector::gliding() const {
    double glide = 0;
    int pairs = 0;
    const size_t n = slots.size();
    for (size_t k = 1; k < n; k++) {
        const double p0 = slots[((size_t)slotPos + k - 1) % n].pitch, p1 = slots[((size_t)slotPos + k) % n].pitch;
        if (p0 > 0 && p1 > 0) {
            glide += std::fabs(std::log(p1 / p0));
            pairs++;
        }
    }
    return pairs > 0 && glide / pairs >= 0.01;
}

}  // namespace bn
