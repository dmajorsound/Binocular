// =====================================================================================================================
//  Binocular - PluginProcessor.h
//
//  The plug-in processor: owns the parameters, the analyzer and the worker thread. The editor reads the analyzer
//  directly and changes parameters through get() / set().
// =====================================================================================================================

#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analyzer.h"
#include "Params.h"

class BinocularProcessor : public juce::AudioProcessor {
public:
    // ---- window size
    // the editor window size, remembered with the project and for the next time the window opens
    // (a new Binocular starts with the size last used in this session)
    static inline std::atomic<int> sessionW{680}, sessionH{520};
    std::atomic<int> editorW{sessionW.load()}, editorH{sessionH.load()};

    // ---- juce::AudioProcessor
    BinocularProcessor();
    ~BinocularProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;

    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock(juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;

    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }

    bool producesMidi() const override { return false; }

    bool isMidiEffect() const override { return false; }

    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }

    int getCurrentProgram() override { return 0; }

    void setCurrentProgram(int) override {}

    const juce::String getProgramName(int) override { return {}; }

    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ---- for the editor
    // a parameter by its number (bn::Param): the value, and a change from the editor (one undo step in the host)
    double get(int number) const;
    void set(int number, double value);

    // the same for a choice (its index) and for a switch
    int choice(int number) const { return (int)std::floor(get(number) + 0.5); }

    bool isOn(int number) const { return get(number) >= 0.5; }

    void toggle(int number) { set(number, isOn(number) ? 0 : 1); }

    void setToDefault(int number);

    juce::AudioParameterFloat* param(int number) const { return params[number]; }

    // The DAW track's name, for the loudness report ("per mix" = per track). 2026-12-16, Bernd's wish for a report:
    // hosts that tell it (most VST3 and AU hosts do) name the report after the track; the others get "Binocular".
    // Asking the user for a name every time was rejected: a report should be one click.
    void updateTrackProperties(const TrackProperties& p) override {
        const juce::ScopedLock sl(trackLock);
        trackName = p.name.value_or(juce::String());
    }

    juce::String getTrackName() const {
        const juce::ScopedLock sl(trackLock);
        return trackName;
    }

    bn::Analyzer analyzer;              // all the measuring (see Analyzer.h)
    std::atomic<bool> surround{false};  // the track is 5.1 or 7.1 (the host's channel layout decides)
    std::atomic<bool> sevenOne{false};  // the track is 7.1 (2026-12-16, Bernd's wish)

    // The DAW position in seconds, as of the last audio block, for the timecode in the window. Why passed on here
    // (2026-12-23, a bug of 1.6.0): the window asked the host itself, but a host has to answer only during its audio
    // callback; at any other time the answer may be wrong or end the program.
    std::atomic<double> position{0.0};

    // The DAW has stopped and "On DAW stop: Hold the picture" holds the meter (the window shows "Held").
    // 2026-12-16 (Bernd's wish: couple Binocular to the DAW transport): after Stop the bands and the goniometer fall
    // back to nothing within a second, so the last picture of a passage could not be read. Held, it stays until Play.
    std::atomic<bool> transportHold{false};

private:
    template <class Real>
    void process(juce::AudioBuffer<Real>& buffer);  // processBlock for 32-bit and 64-bit audio
    bn::Settings settings() const;                  // the parameters as the analyzer needs them

    // the host parameters, indexed by their number (1 .. kNumParams; 0 and removed numbers stay empty)

    // room for the parameter numbers 1 .. 47 (2026-12-18: was 32, which the integrated / short-term bar switches,
    // numbers 31 and 32, reached: number 32 would have been written past the end)
    static constexpr int kMaxParam = 48;
    juce::AudioParameterFloat* params[kMaxParam]{};
    std::vector<double> silence;      // zeros for a channel the host does not send
    juce::CriticalSection trackLock;  // the host may set the track name on any thread
    juce::String trackName;

    // the transport of the last block (audio thread only): for "On DAW play" and "On DAW stop"
    bool wasPlaying = false;
    bool transportSeen = false;  // the host has reported playback at least once

    bool brokenNoted = false;  // audio thread only: broken samples are in the error log (once per instance is enough)

    // the FFT work of the meter (bands, offset, polarity) off the audio thread; it rests while no window is open
    struct Worker : juce::Thread {
        explicit Worker(bn::Analyzer& a) : juce::Thread("Binocular analysis"), an(a) {}

        void run() override {
            while (!threadShouldExit()) {
                // an exception in the analysis is written to the error log instead of ending the DAW
                try {
                    an.work();
                } catch (const std::exception& e) {
                    logException(e.what());
                } catch (...) {
                    logException("unknown");
                }
                pollLog();  // writes what the audio thread reported to the error log
                wait(an.displays.load() > 0 ? 4 : 50);
            }
        }

        static void logException(const char* what);  // (PluginProcessor.cpp)
        static void pollLog();
        bn::Analyzer& an;
    };

    Worker worker{analyzer};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BinocularProcessor)
};
