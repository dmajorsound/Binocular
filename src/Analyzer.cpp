// =====================================================================================================================
//  Binocular - Analyzer.cpp
//
//  One block of audio on its way through the measuring parts (see Analyzer.h).
// =====================================================================================================================

#include "Analyzer.h"

#include <cmath>

namespace bn {

// Called from prepareToPlay(): a new sample rate or a restart of playback in the host. Everything starts again.
void Analyzer::prepare(double sr, const Settings& s) {
    sampleRate = sr;
    clearLows = false;
    bandAnalyzer.prepare(sr, s);
    totalMeter.prepare(sr);
    totalMeter.reset();
    goniometer.clear();
    vectorscope.prepare(sr);
    loudness.prepare(sr, s);
}

// The two sides the band pages compare: L / R, or in 5.1 and 7.1 the stereo downmix Lo / Ro (the plug-in always uses
// the downmix; front and surround remain for the tests).
static void comparedSides(const double* x, const Settings& s, double& left, double& right) {
    left = x[0];
    right = x[1];
    if (!s.surround || s.pair == 0)
        return;

    // 7.1 folds to 5.1 first: Ls = (Lss + Lrs) at -3 dB each, Rs the same (2026-12-16, 7.1). Why: this is the 7.1 to
    // 5.1 fold-down of Dolby's decoders, so a 7.1 mix and its own 5.1 fold-down give the same Lo / Ro, and the downmix
    // presets keep their meaning. Rejected: each of the four surrounds at the 5.1 surround gain straight into Lo / Ro
    // (the surrounds would come out 3 dB louder than in the 5.1 chain).
    const double ls = s.sevenOne ? 0.70710678 * (x[4] + x[6]) : x[4];
    const double rs = s.sevenOne ? 0.70710678 * (x[5] + x[7]) : x[5];
    if (s.pair == 1) {
        left = ls;
        right = rs;
    } else {
        // Lo = L + c C + s Ls + l LFE, Ro = R + c C + s Rs + l LFE
        left = x[0] + s.dmxCentre * x[2] + s.dmxSurround * ls + s.dmxLfe * x[3];
        right = x[1] + s.dmxCentre * x[2] + s.dmxSurround * rs + s.dmxLfe * x[3];
    }
}

// Is this a sample that audio can have? Not a number, infinite, or beyond +120 dBFS: something before Binocular is
// broken.
static bool isAudio(double sample) {
    return std::abs(sample) <= 1e6;  // false for "not a number", too
}

// One block of audio (audio thread): settings that changed, then every sample through the parts, then the results for
// the editor.
template <class Real>
void Analyzer::process(const Real* const* ch, int n, const Settings& s, const Transport& t) {
    const bool running = !s.frozen;                                   // off: the display keeps its last picture
    const bool shown = displays.load(std::memory_order_relaxed) > 0;  // no window: bands, goniometer, vectorscope rest
    const bool clear = clearLows.exchange(false);
    const int channelsIn = s.channels();

    if (bandAnalyzer.beginBlock(s, clear))
        totalMeter.reset();  // the averages belong to the old band layout or input
    loudness.beginBlock(s, t, resetLoudness.exchange(false));

    if (running) {
        totalMeter.beginBlock(s, n, clear);
        double x[kMaxCh] = {};
        for (int i = 0; i < n; i++) {
            for (int c = 0; c < channelsIn; c++) {
                x[c] = (double)ch[c][i];
                // A broken sample counts as silence (2026-12-23, a bug of 1.6.0): the filters and averages remember
                // what came in, so a single one left every reading empty until the next reset.
                if (!isAudio(x[c])) {
                    x[c] = 0;
                    brokenSamples = true;
                }
            }

            // a tiny alternating offset keeps the averages and filters out of slow denormal numbers
            denormal = -denormal;
            double left, right;
            comparedSides(x, s, left, right);
            left += denormal;
            right += denormal;
            totalMeter.process(left, right);
            if (shown) {
                goniometer.process(left, right);
                bandAnalyzer.push(left, right);
                if (s.surround)
                    vectorscope.process(x, channelsIn);
            }
            loudness.process(x, denormal);
        }
        if (shown) {
            goniometer.endBlock();
            bandAnalyzer.endBlock(n);
        }
        loudness.endBlock();
    }
    if (!async)
        work();  // no worker: the FFT work of this block right here
}

// the host may send 32-bit or 64-bit audio
template void Analyzer::process<float>(const float* const*, int, const Settings&, const Transport&);
template void Analyzer::process<double>(const double* const*, int, const Settings&, const Transport&);

}  // namespace bn
