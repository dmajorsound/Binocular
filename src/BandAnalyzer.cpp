// =====================================================================================================================
//  Binocular - BandAnalyzer.cpp
//
//  The frequency bands, in the order of this file: the band layout, the audio side, the FFT work, the offset, the held
//  lows (see BandAnalyzer.h).
// =====================================================================================================================

#include "BandAnalyzer.h"

#include <algorithm>
#include <cmath>
#include "HeldLow.h"
#include "fft.h"

namespace bn {

static constexpr double kTiny = 1e-24, kTiny12 = 1e-12;  // guards against log(0) and division by 0
static constexpr double kPi = 3.141592653589793;
static constexpr int kMaxFft = 32768;

// what the band pages compare, as one number: stereo, or in 5.1 / 7.1 front, surround or downmix.
// When it changes, the band layout is set up again (the old spectra belong to other signals).
// (2026-12-16, 7.1: its own numbers, 20..22, so a switch between 5.1 and 7.1 also starts the spectra again)
static int inputKey(const Settings& s) {
    return s.surround ? (s.sevenOne ? 20 : 10) + s.pair : 0;
}

// All buffers are allocated here, once, so the audio thread never allocates memory while measuring.
BandAnalyzer::BandAnalyzer(BandReadings& readings, const TotalReadings& totalReadings)
    : out(readings), total(totalReadings) {
    static const bool fftReady = (WDL_fft_init(), true);
    (void)fftReady;
    historyL.assign(kHistory, 0.0);
    historyR.assign(kHistory, 0.0);
    fft.assign(2 * kMaxFft, 0.0);
    for (auto* v : {&sumXx, &sumYy, &sumXy})
        v->assign(kMaxFft / 2 + 1, 0.0);
    for (auto* e : {&longFft, &shortFft}) {
        const size_t size = e == &longFft ? kMaxFft : kMaxFft / 4;
        e->window.reserve(size);
        for (auto* v : {&e->xx, &e->yy, &e->xy})
            v->reserve(size / 2);
    }
    longFft.xyi.reserve(kMaxFft / 2);
}

// ---------------------------------------------------------------------------------------------------------------------
//  The band layout
// ---------------------------------------------------------------------------------------------------------------------

void BandAnalyzer::prepare(double sr, const Settings& s) {
    std::lock_guard<std::mutex> lock(workLock);  // not on the audio thread: may wait for the worker
    sampleRate = sr;
    pendingSamples = 0;
    offsetTurn = 0;
    setup(s);
}

// An empty spectrum. The window is worked out only when the size changes: a new band layout runs on the audio thread,
// and the window depends on the sample rate alone (2026-12-23).
void BandAnalyzer::Engine::setup(int newSize, int newHop) {
    if (newSize != size) {
        window.resize((size_t)newSize);
        for (int i = 0; i < newSize; i++)
            window[(size_t)i] = 0.5 - 0.5 * std::cos(2 * kPi * (i + 0.5) / newSize);
    }
    size = newSize;
    hop = newHop;
    hopCount = 0;
    due = -1;
    for (auto* v : {&xx, &yy, &xy})
        v->assign((size_t)size / 2, 0.0);
}

// Log-spaced bands from 20 Hz to 20 kHz, read from an FFT cross-spectrum. A band takes the short FFT (fast) when it is
// at least 3 of its bins wide, otherwise the long FFT (fine enough for the bass). The long FFT always runs: it also
// finds the offset and the polarity.
void BandAnalyzer::setup(const Settings& s) {
    bandsIndex = s.bandsIndex;
    selectivity = s.selectivity;
    input = inputKey(s);

    const int size = sampleRate <= 50000 ? kMaxFft / 2 : kMaxFft;  // 2.9 Hz per bin at 48 and 96 kHz
    longFft.setup(size, size / 16);                                // ~47 times per second
    longFft.xyi.assign((size_t)size / 2, 0.0);
    shortFft.setup(size / 4, size / 32);  // 4096 at 48 kHz: about 85 ms, ~94 times per second
    std::fill(historyL.begin(), historyL.end(), 0.0);
    std::fill(historyR.begin(), historyR.end(), 0.0);
    writePos = 0;

    out.bands = kBandCounts[std::clamp(s.bandsIndex, 0, 9)];
    out.lowHz = 20;
    out.highHz = std::min(20000.0, 0.45 * sampleRate);
    const double spacing = std::log(out.highHz / out.lowHz) / std::log(2.0) / out.bands;  // octaves per band
    const double width =
        spacing * std::pow(2.0, 1 - 2 * s.selectivity / 100);  // 0 %: twice the spacing, 50 %: the spacing, 100 %: half
    for (int i = 0; i < out.bands; i++) {
        const size_t b = (size_t)i;
        const double centre = out.lowHz * std::pow(out.highHz / out.lowHz, (i + 0.5) / out.bands);
        const double low = centre * std::pow(2.0, -width / 2), high = centre * std::pow(2.0, width / 2);

        Band& bd = band[b];
        bd = {};
        bd.isShort = (high - low) * shortFft.size / sampleRate >= 3;
        const int fftSize = bd.isShort ? shortFft.size : longFft.size;
        const auto bin = [&](double hz) {
            return std::max(0.5, std::min(fftSize / 2 - 1.0, hz * fftSize / sampleRate + 0.5));
        };
        bd.edgeLow = bin(low);
        bd.edgeHigh = bin(high);

        out.centerHz[b] = centre;
        out.corr[b] = 0;
        out.level[b] = kNoReading;
        out.hasSignal[b] = false;
        out.monoLoss[b] = 0;
        out.corrHeld[b] = 1;
        out.monoHeld[b] = 0;
    }
    out.offsetFound = false;
    out.offsetSamples = 0;
    out.polarity = 1;
    out.setupCount++;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The audio side
// ---------------------------------------------------------------------------------------------------------------------

bool BandAnalyzer::beginBlock(const Settings& s, bool clear) {
    if (clear)
        clearHolds = true;
    averaging.store(s.averagingMs, std::memory_order_relaxed);
    holdMode.store(s.hold, std::memory_order_relaxed);

    if (s.bandsIndex == bandsIndex && s.selectivity == selectivity && inputKey(s) == input)
        return false;
    // the worker busy right now: next block (never wait on the audio thread)
    std::unique_lock<std::mutex> lock(workLock, std::try_to_lock);
    if (!lock.owns_lock())
        return false;
    setup(s);
    return true;
}

// one more sample since the last frame; when the next one is complete, it is due for work()
void BandAnalyzer::markDue(Engine& e) {
    if (++e.hopCount < e.hop)
        return;
    e.hopCount = 0;
    e.due.store((writePos - e.size) & (kHistory - 1), std::memory_order_release);
}

void BandAnalyzer::push(double left, double right) {
    historyL[(size_t)writePos] = left;
    historyR[(size_t)writePos] = right;
    writePos = (writePos + 1) & (kHistory - 1);
    markDue(longFft);
    markDue(shortFft);
}

void BandAnalyzer::endBlock(int samples) {
    pendingSamples.fetch_add(samples, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------------------------------------------------
//  The FFT work
// ---------------------------------------------------------------------------------------------------------------------

void BandAnalyzer::work() {
    std::lock_guard<std::mutex> lock(workLock);
    const double averagingMs = averaging.load();
    const int shortStart = shortFft.due.exchange(-1), longStart = longFft.due.exchange(-1);
    if (shortStart >= 0)
        frame(shortFft, shortStart, averagingMs);

    // the offset search runs on every second long frame (it costs one more FFT)
    if (longStart >= 0) {
        frame(longFft, longStart, averagingMs);
        if ((++offsetTurn & 1) != 0)
            findOffset();
    }

    const long long samples = pendingSamples.exchange(0);
    const bool clear = clearHolds.exchange(false);
    if (samples > 0 || clear)
        hold(holdMode.load(), samples / sampleRate, clear);
}

// one frame of one FFT, and the bands it serves
void BandAnalyzer::frame(Engine& e, int start, double averagingMs) {
    spectrum(e, start, 1 - std::exp(-e.hop / (std::max(1.0, averagingMs) * 0.001 * sampleRate)));
    readBands(e);
}

// One complex FFT carries both sides: left in the real part, right in the imaginary part. The spectra are split again
// with the symmetry of real signals, then every bin is smoothed with the averaging time (k = 1 - e^(-hop / time)).
void BandAnalyzer::spectrum(Engine& e, int start, double k) {
    const int n = e.size;
    double* f = fft.data();

    // the input history is a ring: up to its end, then on from its start
    const auto windowed = [&](int from, int to, int history) {
        const double *l = historyL.data() + history, *r = historyR.data() + history, *w = e.window.data() + from;
        double* z = f + 2 * from;
        for (int i = 0; i < to - from; i++) {
            z[2 * i] = l[i] * w[i];
            z[2 * i + 1] = r[i] * w[i];
        }
    };
    const int untilEnd = std::min(n, kHistory - start);
    windowed(0, untilEnd, start);
    windowed(untilEnd, n, 0);
    WDL_fft((WDL_FFT_COMPLEX*)f, n, 0);

    // Split the two real spectra (X[k] = (Z[k] + Z*[n-k]) / 2, Y[k] = (Z[k] - Z*[n-k]) / 2i) and smooth. WDL's FFT
    // leaves the bins in its own order: `place` says where each one is (2026-12-23: read there directly; before, the
    // whole spectrum was copied and sorted first).
    const int* place = WDL_fft_permute_tab(n);
    const bool wantsPhase = !e.xyi.empty();
    for (int b = 1; b < n / 2; b++) {
        const double *z = f + 2 * place[b], *mirror = f + 2 * place[n - b];
        const double xr = (z[0] + mirror[0]) * 0.5, xi = (z[1] - mirror[1]) * 0.5;
        const double yr = (z[1] + mirror[1]) * 0.5, yi = (mirror[0] - z[0]) * 0.5;
        const size_t i = (size_t)b;
        e.xx[i] += (xr * xr + xi * xi - e.xx[i]) * k;
        e.yy[i] += (yr * yr + yi * yi - e.yy[i]) * k;
        e.xy[i] += (xr * yr + xi * yi - e.xy[i]) * k;
        if (wantsPhase)
            e.xyi[i] += (xi * yr - xr * yi - e.xyi[i]) * k;
    }
}

// The bands that this FFT serves. Running sums over the bins let every band read its power between two fractional bin
// edges in constant time, however wide it is.
void BandAnalyzer::readBands(const Engine& e) {
    const int bins = e.size / 2;
    for (int b = 0; b < bins; b++) {
        const size_t i = (size_t)b;
        sumXx[i + 1] = sumXx[i] + e.xx[i];
        sumYy[i + 1] = sumYy[i] + e.yy[i];
        sumXy[i + 1] = sumXy[i] + e.xy[i];
    }

    const double norm = 2.0 / (e.size * (double)e.size * 0.375);  // bin power to signal power (Hann, one-sided)
    const auto sumUpTo = [&](const std::vector<double>& sum, double edge) {
        const int b = std::min((int)edge, bins - 1);
        return sum[(size_t)b] + (edge - b) * (sum[(size_t)b + 1] - sum[(size_t)b]);
    };
    for (int i = 0; i < out.bands; i++) {
        const Band& bd = band[(size_t)i];
        if (bd.isShort != (&e == &shortFft))
            continue;
        const auto power = [&](const std::vector<double>& sum) {
            return (sumUpTo(sum, bd.edgeHigh) - sumUpTo(sum, bd.edgeLow)) * norm;
        };
        setBand(i, power(sumXx), power(sumYy), power(sumXy));
    }
}

// One band from its powers (xx: left, yy: right) and the real cross power xy:
//   correlation = xy / sqrt(xx * yy)                       (+1 identical, 0 unrelated, -1 opposite polarity)
//   mono loss   = power of (L + R) / power of 2 L and 2 R   (0 dB: nothing lost, very negative: cancels in mono)
void BandAnalyzer::setBand(int i, double xx, double yy, double xy) {
    const size_t b = (size_t)i;
    const double both = std::sqrt(std::fabs(xx * yy));
    out.corr[b] = both > kTiny ? std::max(-1.0, std::min(1.0, xy / both)) : 0;
    out.level[b] = 10 * std::log10(0.5 * (xx + yy) + kTiny);
    // one side silent: correlation 0, still shown
    out.hasSignal[b] = 10 * std::log10(xx + kTiny) > -100 || 10 * std::log10(yy + kTiny) > -100;
    out.monoLoss[b] = 10 * std::log10(std::max(kTiny12, (xx + yy + 2 * xy) / (2 * (xx + yy) + kTiny)));
}

// ---------------------------------------------------------------------------------------------------------------------
//  Time offset and polarity
// ---------------------------------------------------------------------------------------------------------------------
//
// GCC-PHAT: only the phase of the cross spectrum is kept (every bin normalized to magnitude 1), transformed back to
// time, and the strongest peak within +-10 ms is the offset. Its sign is the polarity; a parabola through the peak and
// its neighbours gives the sub-sample part. The result counts only when the peak stands clearly above the rest (8 times
// the RMS).
void BandAnalyzer::findOffset() {
    const int n = longFft.size;
    double* f = fft.data();
    std::fill(f, f + 2 * n, 0.0);
    const int* place = WDL_fft_permute_tab(n);  // the way back wants the bins in the FFT's own order
    for (int b = 1; b < n / 2; b++) {
        const double re = longFft.xy[(size_t)b], im = longFft.xyi[(size_t)b];
        const double magnitude = std::sqrt(re * re + im * im);
        if (magnitude > kTiny) {
            double *z = f + 2 * place[b], *mirror = f + 2 * place[n - b];
            z[0] = mirror[0] = re / magnitude;
            z[1] = im / magnitude;
            mirror[1] = -im / magnitude;
        }
    }
    WDL_fft((WDL_FFT_COMPLEX*)f, n, 1);

    // the strongest peak within +-10 ms
    const auto at = [&](int lag) {
        return f[2 * ((lag + n) % n)];
    };
    const int maxLag = (int)std::floor(0.01 * sampleRate);
    double peak = 0, squares = 0;
    int peakLag = 0;
    for (int lag = -maxLag; lag <= maxLag; lag++) {
        const double v = at(lag);
        squares += v * v;
        if (std::fabs(v) > std::fabs(peak)) {
            peak = v;
            peakLag = lag;
        }
    }

    // refine between the samples, and judge how clear the peak is
    const double before = std::fabs(at(peakLag - 1)), top = std::fabs(peak), after = std::fabs(at(peakLag + 1));
    const double den = before - 2 * top + after;
    const double fraction = std::fabs(den) >= 0.00001 ? std::max(-0.5, std::min(0.5, 0.5 * (before - after) / den)) : 0;
    const double clearness = squares > 0 ? top / std::sqrt(squares / (2 * maxLag + 1)) : 0;
    out.offsetFound = clearness > 8 && total.totalValid;
    out.offsetSamples = peakLag + fraction;
    out.polarity = peak < 0 ? -1 : 1;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The held lows
// ---------------------------------------------------------------------------------------------------------------------

// The lowest correlation and the deepest mono loss of every band stay visible (HeldLow.h).
void BandAnalyzer::hold(int mode, double seconds, bool clear) {
    for (int i = 0; i < out.bands; i++) {
        const size_t b = (size_t)i;
        if (out.hasSignal[b]) {
            holdLow(out.corrHeld[b], band[b].corrHeldFor, out.corr[b], mode, seconds, 0.5, clear);
            holdLow(out.monoHeld[b], band[b].monoHeldFor, out.monoLoss[b], mode, seconds, 6, clear);
        } else if (clear) {
            out.corrHeld[b] = 1;
            band[b].corrHeldFor = 0;
            out.monoHeld[b] = 0;
        }
    }
}

}  // namespace bn
