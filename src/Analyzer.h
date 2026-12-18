// =====================================================================================================================
//  Binocular - Analyzer.h
//
//  The measuring part of Binocular. It knows nothing about JUCE or the window; it takes audio and produces readings:
//
//    - correlation and mono loss in 4 to 256 frequency bands, plus the time offset and polarity between the two sides
//    - the full-signal correlation, balance and width, and the goniometer trace
//    - for 5.1 and 7.1: the energy vector of the speakers (the vectorscope) and the stereo downmix for the band pages
//    - loudness after ITU-R BS.1770 / EBU R128: momentary, short-term, integrated, loudness range, true peak,
//      a dialog-gated value (with Binocular's own dialog detection) and a history for the graph
//
//  Threads:
//    - process() runs on the audio thread. It does the work that has to see every sample: loudness, true peak,
//      dialog detection, the goniometer, and copying the input into a history buffer for the FFTs.
//    - work() does the FFT work (bands, offset, polarity). The plug-in calls it from a worker thread (async = true);
//      the tests leave async off, and process() then calls it at the end of every block.
//    - With no window open (displays == 0) the bands, the goniometer and the vectorscope rest; loudness and true peak
//      always run, so a measurement is never interrupted by closing the window.
//    - The editor reads the results without a lock. A reading may be one block old, which a meter never shows.
//      Requests from the editor (clear the lows, reset the loudness) go through atomics.
// =====================================================================================================================

#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>
#include "LeqM.h"

namespace bn {

// ---------------------------------------------------------------------------------------------------------------------
//  The settings of one block, read from the parameters by the processor before every block.
// ---------------------------------------------------------------------------------------------------------------------
struct Settings {
    int bandsIndex = 7;       // 0..9: 4, 8, 12, 16, 24, 32, 48, 64, 128, 256 bands
    double selectivity = 50;  // %
    double averagingMs = 300;
    int hold = 1;         // 0 off, 1 three seconds, 2 infinite
    bool frozen = false;  // switched off: the meter keeps its last picture
    int measure = 1;      // loudness: 0 always, 1 while the DAW plays, 2 by timecode
    int span = 1;         // history: 0..6 = 1, 5, 15, 30 min, 1, 2, 5 h
    double dmxCentre = 0.70710678, dmxSurround = 0.70710678, dmxLfe = 0;  // downmix gains (linear)
    bool surround = false;  // the track is 5.1 or 7.1: channels come as L, R, C, LFE, Ls, Rs (+ Lrs, Rrs in 7.1)
    // 7.1 (2026-12-16, Bernd's wish: film mixes are often 7.1): the track is 7.1, channels come as
    // L, R, C, LFE, Lss, Rss, Lrs, Rrs (sides in slots 4 / 5 where 5.1 has its surrounds, the rears added at 6 / 7).
    // Why an extra flag and not a channel count instead of 'surround': everything that is true for 5.1 (downmix,
    // vectorscope, the centre-weighted dialog mix) stays true for 7.1, so 'surround' keeps meaning "not stereo" and
    // the code that only 7.1 needs asks for this flag. Rejected: a separate 7.1 code path (twice the code to keep
    // right).
    bool sevenOne = false;
    bool leqLfe = true;  // Leq(m): the LFE counts (ISO 21727 Table 2), 2026-12-18, Bernd confirmed the same day
    int pair = 0;        // 5.1: what the band pages compare: 0 front (L / R), 1 surround (Ls / Rs), 2 the stereo
                         // downmix (Lo / Ro with the gains above). The plug-in always uses 2 (5.1 as a whole);
                         // 0 and 1 stay for the tests.
};

// where the DAW is, for "measure while playing" and the timecode
struct Transport {
    bool playing = false;  // playing or recording
    double position = 0;   // seconds from the project start
};

// ---------------------------------------------------------------------------------------------------------------------
//  The analyzer itself. One per plug-in instance.
// ---------------------------------------------------------------------------------------------------------------------
class Analyzer {
public:
    static constexpr int kMaxBands = 256;
    static constexpr int kBandCounts[10] = {4, 8, 12, 16, 24, 32, 48, 64, 128, 256};
    static constexpr int kGonioSize = 8192;  // goniometer ring (a power of 2)
    static constexpr int kSlots = 180000;    // loudness timeline: 5 hours of 100 ms
    static constexpr int kHistBins = 800;    // 0.1 LU from -70 to +10 LUFS
    static constexpr int kSteps = 360;       // history graph steps

    Analyzer();

    // a fresh start at this sample rate: every reading, the loudness measurement, the history
    void prepare(double sampleRate, const Settings& s);

    // ch: the input, 2 channels (L, R), 6 (L, R, C, LFE, Ls, Rs) or 8 (L, R, C, LFE, Lss, Rss, Lrs, Rrs)
    template <class Real>
    void process(const Real* const* ch, int n, const Settings& s, const Transport& t);

    // the FFT work that is due (bands, offset, polarity, the held lows). Thread-safe against process().
    void work();
    bool async = false;            // true: a worker thread calls work(); false: process() does
    std::atomic<int> displays{1};  // open editors; 0: bands, goniometer and vectorscope rest

    // ---- requests from the editor
    std::atomic<bool> clearLows{false};      // the held lows start again
    std::atomic<bool> resetLoudness{false};  // a new loudness measurement

    // ---- readings (audio thread writes, editor reads)
    double sampleRate = 48000;
    int bands = 64;      // bands in use
    int setupCount = 0;  // counts every new band layout (the editor drops its reference curve)
    double lowHz = 20, highHz = 20000;
    std::array<double, kMaxBands> corr{}, level{}, monoLoss{}, corrHeld{}, monoHeld{}, centerHz{};
    std::array<bool, kMaxBands> hasSignal{};

    // the full signal
    double total = 0, totalHeld = 1;  // correlation
    bool totalValid = false;
    double levelL = -200, levelR = -200, balanceDb = 0, widthDb = -60;

    // time offset and polarity between the sides
    bool offsetFound = false;
    double offsetSamples = 0;  // negative: the second side (right) is late
    int polarity = 1;

    // goniometer: side (x) and mid (y) of the last samples, the write position
    std::array<float, kGonioSize> gonioX{}, gonioY{};
    std::atomic<int> gonioWrite{0};

    // 5.1 / 7.1 vectorscope: where the sound comes from. Every 32 samples the energy vector of the speakers
    // (5.1: L, R, C, Ls, Rs at -30, +30, 0, -110, +110 degrees after ITU-R BS.775; 7.1: the sides at -90 / +90 and the
    // rears at -135 / +135 degrees after ITU-R BS.2051 system I): x to the right, y to the front, length 0..1
    // (1 = one speaker alone, toward 0 = spread over all). Silence is stored as NaN.
    // kMaxCh: the most channels Binocular reads (7.1; 2026-12-16, before: 6 for 5.1)
    static constexpr int kMaxCh = 8;
    static constexpr int kVecSize = 4096;
    std::array<float, kVecSize> vecX{}, vecY{};
    std::atomic<int> vecWrite{0};
    std::array<double, kMaxCh> channelPower{};  // per channel, averaged over 30 ms

    // loudness
    int channels = 2;  // 2, 6 (5.1) or 8 (7.1)
    bool measuring = false;
    double dialog = -200;    // dialog-gated integrated loudness (only the parts found to be dialog)
    double dialogShare = 0;  // how much of the measurement is dialog, 0..1
    bool speechNow = false;  // the detector hears dialog right now
    double momentary = -200, shortTerm = -200, integrated = -200, range = -1;
    double truePeakMax = 0;  // linear, 0 = none yet
    double momentaryMax = -200, shortTermMax = -200;
    int measuredSlots = 0;                           // 100 ms slots in the measurement
    std::array<std::atomic<float>, kMaxCh> peaks{};  // true peak per channel since the editor last took it
    // history graph: 360 steps of momentary energy (sum and count), the newest step
    std::array<double, kSteps> stepEnergy{}, stepCount{};
    int newestStep = -1;
    long long historyCount = 0;  // measured slots so far

    // how many 100 ms slots one history span covers (span: 0..6 = 1, 5, 15, 30 min, 1, 2, 5 h)
    static int spanSlots(int span);

    // ---- the whole measurement, slot by slot (for the whole-mix graph, its outlier markers and the loudness report)
    // Why (2026-12-16, Bernd's wish for a loudness history over the whole mix and a report): the history graph above
    // only keeps 360 steps of the chosen span, and only the momentary energy. The timeline of 100 ms slots already
    // held momentary and short-term for up to 5 hours; it now also keeps each slot's true peak, and the first and
    // last measured slot, so the window and the report can read the whole mix. A second, separate recording for the
    // report was rejected: it would double the memory and could disagree with the numbers on screen.
    // Read from the window without a lock, like the other readings (a slot may be one block old).
    struct SlotReading {
        bool used = false;     // measured
        double momentary = 0;  // energy of the 400 ms block ending in this slot (0: not a full block yet)
        double shortTerm = 0;  // energy of the 3 s window ending in this slot (0: not a full window yet)
        double truePeak = 0;   // the highest true peak in this slot, linear
        bool dialog = false;   // the detector heard dialog
        double leqm = 0;       // M-weighted power of this slot (Leq(m), 2026-12-18)
    };

    SlotReading slotAt(long long slot) const;  // one slot of the timeline (slot: as Settings::measure counts them)
    long long firstSlot = 0, lastSlot = -1;    // the measured slots; lastSlot < firstSlot: nothing measured yet

    // Leq(m) after ISO 21727 over the whole measurement (dB, -200: none), for cinema trailers and ads (2026-12-18,
    // Bernd's wish). It counts every measured slot, silence included: ISO 21727 averages the whole programme without a
    // gate. Measured on the same 100 ms slots as the loudness, so in Timecode mode a part played again replaces its
    // old values here too. See LeqM.h.
    double leqm = -200;

private:
    // ---- correlation: setup and the FFT work
    void setup(const Settings& s);  // a new band layout (band count, selectivity, sample rate or input changed)
    void spectrum(int n, int start, const std::vector<double>& win, double* sx, double* sy, double* sc, double* si,
                  double kf);
    void bandsFromSpectrum(int engine, int n, const double* sx, const double* sy, const double* sc, double* cx,
                           double* cy, double* cc);
    void band(int i, double xx, double yy, double xy);  // one band's readings from its powers and cross power
    void longFrame(double averagingMs);                 // the long FFT (low bands), every hopLong samples
    void shortFrame(double averagingMs);                // the short FFT (high bands, faster), every hopShort samples
    void findOffset();                                  // time offset and polarity by cross-correlation (GCC-PHAT)
    void bandHolds(int hold, double dt, bool clear);    // the held lows per band (worker side)
    void totalValues(int hold, double dt, bool clear);  // the full-signal readings (audio side, cheap)

    // ---- loudness
    void loudnessFilters();                                                   // K-weighting and true peak filters
    void loudnessReset();                                                     // a new, empty measurement
    void histogram(double e, double* counts, double* energies, double sign);  // add (+1) or remove (-1) a block
    void store(long long slot, double em, double es, bool isDialog, double tp, double leq);  // one finished 100 ms slot
    void addToHistory(double e, int span);  // one slot into the history graph
    void rebuildHistory(int span);          // the graph again, for a new span
    void finishSlot(int span);              // close the running slot
    void loudnessValues();                  // integrated, range, dialog
    bool detectSpeech();                    // is the last slot dialog?

    // correlation engine
    int fftLong = 16384, hopLong = 1024, fftShort = 4096, hopShort = 512;
    std::array<double, kMaxBands> held_t{}, monoHeld_t{}, edgeLo{}, edgeHi{};
    std::array<bool, kMaxBands> shortEngine{};
    std::vector<double> histL, histR;  // input history, 65536 each
    std::vector<double> fftBuf;        // complex, up to 32768
    std::vector<double> winLong, winShort;
    std::vector<double> sxx, syy, sxy, sxi, cxx, cyy, cxy;  // long spectrum: smoothed powers, cross part, running sums
    std::vector<double> s2x, s2y, s2c, c2x, c2y, c2c;       // short spectrum
    int histWrite = 0, hopCount = 0, hopCount2 = 0, frameStart = 0, frameStart2 = 0, offsetTurn = 0;
    std::vector<double> fftTmp;  // the FFT's order, sorted back (no allocation while measuring)

    // ---- the hand-over between the audio thread and work()
    std::mutex workLock;                         // work() and a new band layout never overlap
    std::atomic<int> dueLong{-1}, dueShort{-1};  // start of the frame that is due, -1: none
    std::atomic<long long> pendingSamples{0};    // samples since the last work(), for the hold times
    std::atomic<double> workAveraging{300};      // the settings work() needs, copied by the audio thread
    std::atomic<int> workHold{1};
    std::atomic<bool> workClear{false};

    // ---- the full signal, the vectorscope, change detection
    double sxyAvg = 0, sxxAvg = 0, syyAvg = 0;  // the full signal
    double totalHeldTime = 0;
    std::array<double, kMaxCh> vecAcc{};
    int vecCount = 0;
    double denormal = 1e-18;  // alternating -360 dB offset keeps the meter averages out of denormals
    int lastBands = -1, lastInput = -1;
    double lastSelectivity = -1, lastRate = -1;

    // ---- loudness engine
    double kb0 = 0, kb1 = 0, kb2 = 0, ka1 = 0, ka2 = 0, hb0 = 1, hb1 = -2, hb2 = 1, ha1 = 0, ha2 = 0;
    std::array<std::array<double, 4>, kMaxCh> kState{};  // K-weighting per channel: shelf z1 z2, high-pass z1 z2
    static constexpr int kTpTaps = 24;                   // true peak: taps per phase
    int oversample = 4;
    std::array<double, 4 * kTpTaps> tpCoef{};  // per phase, kTpTaps each
    std::array<std::array<double, 32>, kMaxCh> tpHist{};
    std::array<double, kMaxCh> tpPrev1{},
        tpPrev2{};  // the last two oversampled values (magnitude): the peak between them
    int tpWrite = 0;
    std::vector<double> slotMom, slotShort;  // per slot of the timeline
    std::vector<char> slotUsed, slotDialog;
    std::vector<double> slotLeq;          // M-weighted power per slot (Leq(m)), 2026-12-18
    double slotLeqSum = 0, leqTotal = 0;  // the slot being filled; the sum over all measured slots
    long long leqSlots = 0;
    LeqM leqMeter;
    bool leqLfeNow = true;
    std::vector<float> slotPeak;  // true peak per slot, linear (2026-12-16: for the outlier markers and the report)
    double slotPeakAcc = 0;       // the true peak of the slot being filled
    std::array<double, kHistBins> dlgCount{}, dlgEnergy{};
    int dialogSlots = 0;

    // dialog detection: a band-limited mix (centre-weighted in 5.1 and 7.1), its voicing (pitch periodicity), its share
    // of the energy and the syllable rhythm of its level. Decided per 100 ms slot, held for half a second.
    double spB[6]{}, spA[4]{};  // band-pass 250 Hz .. 3.5 kHz: high-pass b0 b1 b2, low-pass b0 b1 b2 / a1 a2 each
    double spHx1 = 0, spHx2 = 0, spHy1 = 0, spHy2 = 0, spLx1 = 0, spLx2 = 0, spLy1 = 0, spLy2 = 0;
    double spBandSum = 0, spFullSum = 0, spDecAcc = 0, spSubSum = 0;
    int spDecim = 6, spDecCount = 0, spSubCount = 0, spSubLen = 1200;
    std::vector<double> spBuf;         // the band-limited mix at ~8 kHz, one slot
    std::array<double, 40> spSubDb{};  // level of the last 40 sub-frames of 25 ms (1 s), dB
    int spSubPos = 0, spSubFilled = 0;
    std::array<char, 10> spVoiced{};  // voicing of the last 10 slots
    int spVoicedPos = 0;
    std::array<double, 10> spRatio{};  // speech-band share of the last 10 slots
    std::array<double, 10> spPitch{};  // pitch of the last 10 slots, Hz (0 = not voiced)
    double spHold = 0;                 // seconds the dialog state still holds

    // ---- the loudness measurement: histograms for the gating, the last 3 s, the slot being filled
    std::vector<double> historyRing;  // momentary energy of every measured slot, in order
    std::array<double, kHistBins> momCount{}, momEnergy{}, stCount{}, stEnergy{};
    std::array<double, 30> last30{};
    int last30Pos = 0, contiguous = 0, measureMode = -1, builtSpan = -1;
    long long currentSlot = -1000000000, previousSlot = -1000000000, measuredSamples = 0;
    double slotSum = 0;
    long long slotCount = 0;
    bool loudnessDirty = false;
    double loudnessRate = -1;
};

}  // namespace bn
