// =====================================================================================================================
//  Binocular - tools/screenshots.cpp
//
//  Renders the Binocular window to PNG files without a DAW: a processor is fed a few seconds of test audio (a stereo
//  mix of tones and noise, or 5.1), then the editor paints into an image at the requested size, page and look.
//  Why (2026-12-16, Bernd's rule "show a picture before every push"): the GUI work (window sizes, contrast and dark
//  room looks, the readings strip, the collapsible controls) needs pictures of every page in every look; before, they
//  were made by hand. Rejected: screenshots from a real DAW (not available on the build server).
//
//  Usage: BinocularShots <output folder>     (writes one PNG per page, look and size; see the list in main)
// =====================================================================================================================

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>
#include <cstdlib>

// a set of parameter values for one picture
struct Shot {
    const char* name;
    int view;       // 0 correlation, 1 mono loss, 2 goniometer, 3 loudness
    int theme;      // 0 dark, 1 light
    int look;       // 0 standard, 1 high contrast, 2 dark room
    int controls;   // 0 shown, 1 hidden
    int w, h;       // window size in pixels
    bool surround;  // 5.1 track
    int overlay;    // 0 none, 1 help, 2 settings, 3 paused (the power button off),
                    // 4 loudness bars M and I only (2026-12-18)
};

// a few seconds of test audio: two tones in phase, one out of phase, a little noise; 5.1 adds centre dialog-like tones
static void feed(BinocularProcessor& p, bool surround, double seconds) {
    const double sr = 48000;
    const int block = 512, nch = surround ? 6 : 2;
    juce::AudioBuffer<float> buf(nch, block);
    juce::MidiBuffer midi;
    juce::Random rnd(7);
    long long t = 0;
    for (int b = 0; b < (int)(seconds * sr / block); b++) {
        for (int i = 0; i < block; i++, t++) {
            const double x = (double)t / sr;
            const double env = 0.6 + 0.4 * std::sin(2 * 3.14159 * 0.25 * x);
            const double inPhase = 0.08 * std::sin(2 * 3.14159 * 220 * x) * env;
            const double wide = 0.035 * std::sin(2 * 3.14159 * 3300 * x);
            const double l = inPhase + wide + 0.03 * (rnd.nextFloat() - 0.5);
            const double r = inPhase - wide + 0.03 * (rnd.nextFloat() - 0.5);
            buf.setSample(0, i, (float)l);
            buf.setSample(1, i, (float)r);
            if (surround) {
                buf.setSample(2, i, (float)(0.06 * std::sin(2 * 3.14159 * 180 * x) * env));
                buf.setSample(3, i, (float)(0.05 * std::sin(2 * 3.14159 * 50 * x)));
                buf.setSample(4, i, (float)(0.02 * (rnd.nextFloat() - 0.5)));
                buf.setSample(5, i, (float)(0.02 * (rnd.nextFloat() - 0.5)));
            }
        }
        p.processBlock(buf, midi);
        p.analyzer.work();
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: BinocularShots <output folder>\n");
        return 1;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    out.createDirectory();

    // clang-format off
    const Shot shots[] = {
        { "corr-dark-m",          0, 0, 0, 0, 680, 520, false, 0 },
        { "corr-light-m",         0, 1, 0, 0, 680, 520, false, 0 },
        { "corr-dark-collapsed",  0, 0, 0, 1, 680, 520, false, 0 },
        { "mono-dark-m",          1, 0, 0, 0, 680, 520, false, 0 },
        { "gonio-dark-m",         2, 0, 0, 0, 680, 520, false, 0 },
        { "loud-dark-m",          3, 0, 0, 0, 680, 520, false, 0 },
        { "loud-light-m",         3, 1, 0, 0, 680, 520, false, 0 },
        { "loud-dark-collapsed",  3, 0, 0, 1, 680, 520, false, 0 },
        { "loud-hc-dark",         3, 0, 1, 0, 680, 520, false, 0 },
        { "loud-hc-light",        3, 1, 1, 0, 680, 520, false, 0 },
        { "loud-darkroom",        3, 0, 2, 0, 680, 520, false, 0 },
        { "corr-hc-dark",         0, 0, 1, 0, 680, 520, false, 0 },
        { "corr-hc-light",        0, 1, 1, 0, 680, 520, false, 0 },
        { "corr-darkroom",        0, 0, 2, 0, 680, 520, false, 0 },
        { "corr-small",           0, 0, 0, 0, 510, 390, false, 0 },
        { "loud-small",           3, 0, 0, 0, 510, 390, false, 0 },
        { "loud-large",           3, 0, 0, 0, 1020, 780, false, 0 },
        { "corr-large",           0, 1, 0, 0, 1020, 780, false, 0 },
        { "settings-dark",        0, 0, 0, 0, 680, 520, false, 2 },
        { "settings-light",       3, 1, 0, 0, 680, 520, false, 2 },
        { "settings-small",       0, 0, 0, 0, 510, 390, false, 2 },
        { "help-dark",            0, 0, 0, 0, 680, 520, false, 1 },
        { "loud-51-dark",         3, 0, 0, 0, 680, 520, true,  0 },
        { "vector-51-dark",       2, 0, 0, 0, 680, 520, true,  0 },
        { "corr-51-collapsed",    0, 0, 0, 1, 680, 520, true,  0 },
        { "corr-paused",          0, 0, 0, 1, 680, 520, false, 3 },
        { "loud-bars-mi",         3, 0, 0, 0, 680, 520, false, 4 },
        // extreme sizes (2026-12-18, Bernd: "better scalability")
        { "x-min-loud",           3, 0, 0, 0, 510, 390, false, 0 },
        { "x-xl-settings",        0, 0, 0, 0, 1360, 1040, false, 2 },
        { "x-tall-corr",          0, 0, 0, 0, 440, 820, false, 0 },
        { "x-tall-loud",          3, 0, 0, 0, 440, 820, false, 0 },
        { "x-wide-corr",          0, 0, 0, 0, 1500, 520, false, 0 },
        { "x-wide-gonio",         2, 0, 0, 0, 1500, 520, false, 0 },
        { "x-huge-loud",          3, 0, 0, 0, 1800, 1300, false, 0 },
        { "x-huge-settings",      0, 0, 0, 0, 1800, 1300, false, 2 },
        { "x-small-help",         0, 0, 0, 0, 510, 390, false, 1 },
        { "loud-wide",            3, 0, 0, 0, 1100, 520, false, 0 },
    };
    // clang-format on

    for (const auto& s : shots) {
        BinocularProcessor p;
        if (s.surround) {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add(juce::AudioChannelSet::create5point1());
            l.outputBuses.add(juce::AudioChannelSet::create5point1());
            p.setBusesLayout(l);
        }
        p.setPlayConfigDetails(s.surround ? 6 : 2, s.surround ? 6 : 2, 48000, 512);
        p.prepareToPlay(48000, 512);
        p.set(bn::pView, s.view);
        p.set(bn::pTheme, s.theme);
        p.set(bn::pMeasure, 0);  // no DAW here: measure always

        p.set(bn::pLook, s.look);
        p.set(bn::pControls, s.controls);

        feed(p, s.surround, 12);
        BinocularProcessor::sessionW = s.w;
        BinocularProcessor::sessionH = s.h;
        p.editorW = s.w;
        p.editorH = s.h;
        std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
        ed->setSize(s.w, s.h);

        if (auto* be = dynamic_cast<BinocularEditor*>(ed.get()))
            be->showOverlayForScreenshot(s.overlay < 3 ? s.overlay : 0);
        if (s.overlay == 3)
            p.set(bn::pFreeze, 1);
        if (s.overlay == 4)
            p.set(bn::pMeterS, 0);

        // two frames: the first fills the layout and the hit areas, the second draws with them; the goniometer
        // afterglow needs a few more
        juce::Image img;
        for (int f = 0; f < 8; f++) {
            feed(p, s.surround, 0.05);
            img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
        }
        const juce::File f = out.getChildFile(juce::String(s.name) + ".png");
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
        std::printf("%s\n", f.getFullPathName().toRawUTF8());
    }
    std::fflush(stdout);
    std::_Exit(0);  // skip the static clean-up (shared typefaces outlive JUCE's shutdown here)
}
