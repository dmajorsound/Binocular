// =====================================================================================================================
//  Binocular - BandAnalyzer.h
//
//  The frequency bands: correlation and mono loss in 4 to 256 bands, and the time offset and polarity between the two
//  sides. It fills BandReadings.
//
//  Two FFTs of the same input history run side by side: a long one, fine enough for the bass, and a short one that
//  reacts faster, for the bands that are wide enough for it.
//
//  Threads: the audio thread only stores the input (push) and marks an FFT frame as due. work() does the FFTs, on a
//  worker thread in the plug-in. If the worker falls behind, older frames are skipped, never queued.
// =====================================================================================================================

#pragma once

#include <array>
#include <atomic>
#include <mutex>
#include <vector>
#include "Readings.h"
#include "Settings.h"

namespace bn {

class BandAnalyzer {
public:
    static constexpr int kBandCounts[10] = {4, 8, 12, 16, 24, 32, 48, 64, 128, 256};

    // total: whether there is any signal decides if a found offset counts
    BandAnalyzer(BandReadings& readings, const TotalReadings& total);

    // ---- not on the audio thread
    void prepare(double sampleRate, const Settings& s);  // a new sample rate: everything starts again (may wait)
    void work();                                         // the FFT work that is due, and the held lows

    // ---- audio thread
    // Before a block: a new band layout if the settings ask for one (then it returns true), and what work() needs.
    // clear: the held lows start again.
    bool beginBlock(const Settings& s, bool clear);

    void push(double left, double right);  // one sample of the two sides
    void endBlock(int samples);            // this many samples were pushed

private:
    static constexpr int kHistory = 65536;  // samples of input kept for the FFTs (a power of 2)

    // one of the two FFTs: its size, its smoothed spectrum, and the frame that is due
    struct Engine {
        int size = 0, hop = 0;        // samples per frame, samples from frame to frame
        std::vector<double> window;   // Hann
        std::vector<double> xx, yy;   // smoothed power per bin, left and right
        std::vector<double> xy, xyi;  // smoothed cross spectrum, real and imaginary part (xyi: only the long FFT)
        int hopCount = 0;
        std::atomic<int> due{-1};  // where the due frame starts in the input history, -1: none

        void setup(int newSize, int newHop);
    };

    // one band: where it reads its spectrum, and how long its held lows have been held
    struct Band {
        bool isShort = false;                     // which FFT serves it
        double edgeLow = 0, edgeHigh = 0;         // its edges in bins of that FFT
        double corrHeldFor = 0, monoHeldFor = 0;  // seconds
    };

    void setup(const Settings& s);  // a new band layout
    void markDue(Engine& e);
    void frame(Engine& e, int start, double averagingMs);
    void spectrum(Engine& e, int start, double k);
    void readBands(const Engine& e);
    void setBand(int i, double xx, double yy, double xy);  // one band's readings from its powers and cross power
    void findOffset();
    void hold(int mode, double seconds, bool clear);

    BandReadings& out;
    const TotalReadings& total;
    double sampleRate = 48000;

    // ---- the settings of this band layout
    int bandsIndex = -1, input = -1;
    double selectivity = -1;

    Engine longFft, shortFft;
    std::array<Band, BandReadings::kMaxBands> band{};
    std::vector<double> historyL, historyR;
    int writePos = 0;
    int offsetTurn = 0;
    std::vector<double> fft;                  // the FFT's work space, complex
    std::vector<double> sumXx, sumYy, sumXy;  // running sums over the bins

    // ---- the hand-over between the audio thread and work()
    std::mutex workLock;                       // work() and a new band layout never overlap
    std::atomic<long long> pendingSamples{0};  // samples since the last work(), for the hold times
    std::atomic<double> averaging{300};
    std::atomic<int> holdMode{1};
    std::atomic<bool> clearHolds{false};
};

}  // namespace bn
