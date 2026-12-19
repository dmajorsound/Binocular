// =====================================================================================================================
//  Binocular - PluginProcessor.cpp
//
//  The plug-in as the host sees it: parameters, channel layouts, the audio callback and the saved state.
//  The audio passes through unchanged; all measuring happens in bn::Analyzer.
// =====================================================================================================================

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ErrorLog.h"
#include "Layout.h"

// ---------------------------------------------------------------------------------------------------------------------
//  Construction: one host parameter per entry of bn::kParams, then the worker thread for the FFT work.
// ---------------------------------------------------------------------------------------------------------------------
BinocularProcessor::BinocularProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    for (const auto& info : bn::kParams) {
        juce::NormalisableRange<float> range((float)info.lo, (float)info.hi, (float)info.step);
        auto attr = juce::AudioParameterFloatAttributes();

        // a choice parameter shows its name in the host ("Netflix"), not the number behind it
        if (info.choices != nullptr) {
            const juce::StringArray items =
                juce::StringArray::fromTokens(juce::String::fromUTF8(info.choices), "|", "");
            const double lo = info.lo;
            attr = attr.withStringFromValueFunction([items, lo](float v, int) {
                const int i = (int)std::floor(v - lo + 0.5);
                return juce::isPositiveAndBelow(i, items.size()) ? items[i] : juce::String(v);
            });
        }

        // the ID "s<number>" never changes, so automation and saved projects find their parameter again
        auto* p = new juce::AudioParameterFloat(juce::ParameterID("s" + juce::String(info.number), 1),
                                                juce::String::fromUTF8(info.name), range, (float)info.def, attr);
        addParameter(p);
        params[info.number] = p;
    }

    // the error log: once per DAW session; also finds sessions that ended in a crash (2026-12-14, PR 1: started here
    // and not in the window, so a crash is found even if the Binocular window is never opened)
    bn::logStart(juce::PluginHostType().getHostDescription());

    analyzer.displays = 0;  // the editor counts itself in
    analyzer.async = true;  // the FFT work runs on the worker
    worker.startThread(juce::Thread::Priority::low);
}

// the worker must stop before the analyzer it works on goes away
BinocularProcessor::~BinocularProcessor() {
    worker.stopThread(2000);
}

// the worker's link to the error log
void BinocularProcessor::Worker::logException(const char* what) {
    bn::logError(bn::LogKind::bug, "analysis", std::string("an unexpected exception in the analysis: ") + what);
}

void BinocularProcessor::Worker::pollLog() {
    bn::logPoll();
}

// ---------------------------------------------------------------------------------------------------------------------
//  Parameters
// ---------------------------------------------------------------------------------------------------------------------

// a parameter's value in its own units (e.g. dB, or the index of a choice)
double BinocularProcessor::get(int number) const {
    return (double)params[number]->get();
}

// a change from the editor: wrapped in a gesture, so the host records it as one undo step and as automation
void BinocularProcessor::set(int number, double value) {
    auto* p = params[number];
    p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1((float)value));
    p->endChangeGesture();
}

// the parameters translated into what the analyzer needs for one block
bn::Settings BinocularProcessor::settings() const {
    bn::Settings s;
    s.bandsIndex = (int)std::floor(get(bn::pBands) + 0.5);
    s.selectivity = get(bn::pSelectivity);
    s.averagingMs = get(bn::pAveraging);
    s.hold = (int)std::floor(get(bn::pHold) + 0.5);
    s.frozen = get(bn::pFreeze) >= 0.5 || transportHold.load();  // switched off, or held while the DAW stands
    s.measure = (int)std::floor(get(bn::pMeasure) + 0.5);
    s.span = (int)std::floor(get(bn::pSpan) + 0.5);

    // 5.1 is measured as a whole: the band pages compare its stereo downmix (the old front / surround switch is gone)
    s.pair = 2;

    // the downmix gains (linear):
    //   ITU-R BS.775   centre and surrounds -3 dB, no LFE
    //   Modern         as Pro Tools' Modern fold-down: surrounds -3 dB, LFE -10 dB (the centre at -3 dB is assumed)
    //   Manual         the user's own values; the LFE all the way down (-40 dB) means off
    const int dm = (int)std::floor(get(bn::pDownmix) + 0.5);
    if (dm == 0) {
        s.dmxCentre = s.dmxSurround = 0.70710678;
        s.dmxLfe = 0;
    } else if (dm == 1) {
        s.dmxCentre = s.dmxSurround = 0.70710678;
        s.dmxLfe = 0.31622777;
    } else {
        s.dmxCentre = std::pow(10.0, get(bn::pDmxCentre) / 20);
        s.dmxSurround = std::pow(10.0, get(bn::pDmxSurround) / 20);
        s.dmxLfe = get(bn::pDmxLfe) <= -39.9 ? 0.0 : std::pow(10.0, get(bn::pDmxLfe) / 20);
    }

    s.surround = surround.load();
    s.sevenOne = sevenOne.load();
    return s;
}

// ---------------------------------------------------------------------------------------------------------------------
//  Channel layouts
// ---------------------------------------------------------------------------------------------------------------------

// isFivePointOne, sevenPointOneMap, isSevenPointOne: see Layout.h

// stereo (or mono in, stereo out), 5.1 and 7.1 (in = out): the host picks what fits the track, Binocular follows
// (7.1 added 2026-12-16, Bernd's wish)
bool BinocularProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (bn::isFivePointOne(out) || bn::isSevenPointOne(out)) {
        if (in != out)
            return false;
    } else if (out != stereo || (in != stereo && in != mono))
        return false;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
//  Audio
// ---------------------------------------------------------------------------------------------------------------------

// Before playback: the layout the host chose, a fresh analyzer for this sample rate, and a block of zeros for channels
// the host does not send (allocated here, not on the audio thread).
void BinocularProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const auto layout = getChannelLayoutOfBus(true, 0);
    sevenOne = bn::isSevenPointOne(layout);
    surround = sevenOne.load() || bn::isFivePointOne(layout);
    analyzer.prepare(sampleRate, settings());
    silence.assign((size_t)juce::jmax(1, samplesPerBlock) * 2, 0.0);
}

// One block: where the DAW is, the channels in Binocular's order, then the analyzer. Nothing is written to the audio,
// except a mono input copied to the second output (the track stays mono-compatible in a stereo slot).
template <class Real>
void BinocularProcessor::process(juce::AudioBuffer<Real>& buffer) {
    // the transport: playing or recording, and the position for Timecode mode
    bn::Transport t;
    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            if (auto secs = pos->getTimeInSeconds())
                t.position = *secs;
            t.playing = pos->getIsPlaying() || pos->getIsRecording();
        }
    }

    // ---- coupling to the DAW transport (2026-12-16, Bernd's wish)
    // On DAW play, "New measurement": every start of playback starts a new loudness measurement and clears the held
    // lows, so each pass through a scene is measured on its own. Not in Timecode mode: there a part played again is
    // meant to replace its earlier measurement, and a reset would throw the rest of the programme away.
    // On DAW stop, "Hold the picture": the meter holds still while the DAW stands. Only once the host has reported
    // playback at least once: a host without a transport (or a standalone player) would otherwise hold Binocular
    // forever. Rejected: following the transport always (Binocular is also used on live input, with the DAW stopped).
    if (t.playing)
        transportSeen = true;
    if (t.playing && !wasPlaying && get(bn::pOnPlay) >= 0.5 && get(bn::pMeasure) < 1.5) {
        analyzer.resetLoudness = true;
        analyzer.clearLows = true;
    }
    wasPlaying = t.playing;
    transportHold = get(bn::pOnStop) >= 0.5 && transportSeen && !t.playing;

    const int n = buffer.getNumSamples();
    if ((int)silence.size() < n * 2)
        silence.assign((size_t)n * 2, 0.0);  // only grows when the host's block grows
    const Real* zeros = reinterpret_cast<const Real*>(silence.data());

    // the main bus: stereo (mono feeds both sides), 5.1 or 7.1, put in the order L, R, C, LFE, Ls, Rs (7.1: + Lrs, Rrs)
    // whatever order the host uses (hosts differ: some send L R C LFE Ls Rs, others L C R Ls Rs LFE)
    auto mainIn = getBusBuffer(buffer, true, 0);
    const int nMain = mainIn.getNumChannels();
    const auto layout = getChannelLayoutOfBus(true, 0);
    int map71[8];
    const bool isSeven = nMain == 8 && bn::sevenPointOneMap(layout, map71);
    const bool isSurround = isSeven || (bn::isFivePointOne(layout) && nMain == 6);
    surround = isSurround;
    sevenOne = isSeven;
    const Real* ch[8] = {zeros, zeros, zeros, zeros, zeros, zeros, zeros, zeros};
    if (isSeven) {
        // 7.1: in the order L, R, C, LFE, Lss, Rss, Lrs, Rrs (see sevenPointOneMap)
        for (int c = 0; c < 8; c++)
            ch[c] = mainIn.getReadPointer(map71[c]);
    } else if (isSurround) {
        using T = juce::AudioChannelSet;
        const T::ChannelType types[6][2] = {{T::left, T::left},
                                            {T::right, T::right},
                                            {T::centre, T::centre},
                                            {T::LFE, T::LFE},
                                            {T::leftSurround, T::leftSurroundSide},
                                            {T::rightSurround, T::rightSurroundSide}};
        for (int c = 0; c < 6; c++) {
            int idx = layout.getChannelIndexForType(types[c][0]);
            if (idx < 0)
                idx = layout.getChannelIndexForType(types[c][1]);
            if (idx >= 0 && idx < nMain)
                ch[c] = mainIn.getReadPointer(idx);
        }
    } else {
        ch[0] = nMain > 0 ? mainIn.getReadPointer(0) : zeros;
        ch[1] = nMain > 1 ? mainIn.getReadPointer(1) : ch[0];
    }

    // an exception here would take the DAW down: the block is skipped and the error log notes it (no locks, no files
    // on the audio thread; the worker writes the entry)
    try {
        analyzer.process(ch, n, settings(), t);
    } catch (...) {
        bn::logFromAudioThread(bn::kAudioException);
    }

    // the audio passes untouched: a mono input goes out on both sides
    if (nMain == 1 && getTotalNumOutputChannels() > 1)
        buffer.copyFrom(1, 0, buffer, 0, 0, n);
}

void BinocularProcessor::processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) {
    process(b);
}

void BinocularProcessor::processBlock(juce::AudioBuffer<double>& b, juce::MidiBuffer&) {
    process(b);
}

// ---------------------------------------------------------------------------------------------------------------------
//  Saved state (in the DAW project)
// ---------------------------------------------------------------------------------------------------------------------
//
// Layout: "RSV1", the number of values, then (number, value) pairs, an empty block (earlier versions kept script data
// there), "SIZE" and the editor window size. Every version writes the same layout, so old projects load in new versions
// and the other way round.
void BinocularProcessor::getStateInformation(juce::MemoryBlock& dest) {
    juce::MemoryOutputStream os(dest, false);
    os.writeInt(0x31565352);  // "RSV1"
    os.writeInt(bn::kNumParams);
    for (const auto& info : bn::kParams) {
        os.writeInt(info.number);
        os.writeDouble(get(info.number));
    }
    os.writeInt(0);
    os.writeInt(0x455A4953);  // "SIZE"
    os.writeInt(editorW.load());
    os.writeInt(editorH.load());
}

// Reading is forgiving: unknown or removed parameters are skipped, a missing size keeps the current one.
void BinocularProcessor::setStateInformation(const void* data, int size) {
    juce::MemoryInputStream is(data, (size_t)size, false);
    if (is.readInt() != 0x31565352) {
        if (size > 0)
            bn::logError(bn::LogKind::error, "project",
                         // 2026-12-14, PR 1: before, unreadable project data was skipped silently, and nobody could
                         // tell why a project opened with default settings
                         "the settings saved in the project were not recognised (" + std::to_string(size) +
                             " bytes); Binocular kept its current settings");
        return;
    }
    const int count = is.readInt();
    for (int i = 0; i < count && !is.isExhausted(); i++) {
        const int number = is.readInt();
        const double value = is.readDouble();
        if (number >= 1 && number < kMaxParam && params[number] != nullptr)  // values of removed parameters are skipped
            params[number]->setValueNotifyingHost(params[number]->convertTo0to1((float)value));
    }
    const int skip = is.readInt();  // script data of earlier versions: not needed
    for (int i = 0; i < skip && !is.isExhausted(); i++)
        is.readFloat();
    if (!is.isExhausted() && is.readInt() == 0x455A4953) {
        const int w = is.readInt(), h = is.readInt();
        // only a plausible size; 340 x 260 stays accepted, so projects saved before 2026-12-18 (when the smallest
        // window was half the base) still load: the editor raises such a size to its new minimum (510 x 390)
        if (w >= 340 && w <= 4000 && h >= 260 && h <= 3000) {
            editorW = w;
            editorH = h;
            if (auto* ed = getActiveEditor()) {  // a project loaded while the window is open
                juce::Component::SafePointer<juce::AudioProcessorEditor> sp(ed);
                juce::MessageManager::callAsync([sp, w, h] {
                    if (sp != nullptr)
                        sp->setSize(juce::jmax(510, w), juce::jmax(390, h));  // the editor's smallest size
                });
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
//  The window, and the entry point the plug-in formats call
// ---------------------------------------------------------------------------------------------------------------------
juce::AudioProcessorEditor* BinocularProcessor::createEditor() {
    return new BinocularEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new BinocularProcessor();
}
