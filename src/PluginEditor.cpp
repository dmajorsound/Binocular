// =====================================================================================================================
//  Binocular - PluginEditor.cpp
//
//  The window itself: opening and closing, its size, the frame clock, the layout, the order in which the parts are
//  drawn, and what lies under the pointer. The parts are in the Editor... files (the list is in PluginEditor.h).
//
//  Layout: every position is in units of the 680 x 520 base window. ux() and uy() turn units into pixels; usc is the
//  scale, wx and ex the extra width and height of a larger window (they go to the display).
// =====================================================================================================================

#include "PluginEditor.h"

#include "ErrorLog.h"
#include "UpdateCheck.h"

static constexpr int kMinW = 510, kMinH = 390, kMaxW = 4000, kMaxH = 3000;

// ---- opening, closing, size

// The window opens with the size it had last (in this project, or else in this session) and starts the update check.
BinocularEditor::BinocularEditor(BinocularProcessor& p) : AudioProcessorEditor(&p), proc(p), an(p.analyzer) {
    an.displays++;  // the bands, goniometer and vectorscope run while a window is open
    setOpaque(true);
    setWantsKeyboardFocus(true);
    setResizable(true, true);
    // The smallest window is the Small size, 510 x 390 (0.75 of the base). 2026-12-18 (Bernd: "better
    // scalability"): before, the window went down to 340 x 260, half the base; there every text was 4 to 5 pixels
    // high and nothing could be read. Rejected: a separate compact layout for tiny windows (a second layout of every
    // page to keep free of overlaps, for a size nobody can read anyway). Projects saved with a smaller window open
    // at this size.
    setResizeLimits(kMinW, kMinH, kMaxW, kMaxH);
    setSize(juce::jlimit(kMinW, kMaxW, p.editorW.load()), juce::jlimit(kMinH, kMaxH, p.editorH.load()));
    sizeReady = true;
    bn::updateCheckStart();  // once per host session, in the background
    startTimerHz(60);
}

// closing the window: the analyzer may rest its display work again (see Analyzer::displays)
BinocularEditor::~BinocularEditor() {
    stopTimer();
    an.displays--;
}

// the size is remembered for the project and for the next window in this session
void BinocularEditor::resized() {
    if (sizeReady) {
        proc.editorW = proc.sessionW = getWidth();
        proc.editorH = proc.sessionH = getHeight();
    }
}

// ---- the frame clock

// about 60 frames per second
void BinocularEditor::timerCallback() {
    bn::updatePoll();  // "download and install": opens the installer once it is there
    bn::logPoll();     // the error log: what the audio thread reported, entries written by another DAW
    checkReadings();
    repaint();
}

// A reading that is not a number (NaN or infinite) would be a bug in the measuring, or invalid samples from the DAW:
// noted once per window in the error log. Logged as a small error, not as a serious "BUG" (2026-12-14, PR 1): the
// DAW itself can send invalid samples, and a red blinking note for something Binocular did not cause would mislead.
void BinocularEditor::checkReadings() {
    if (readingBad)
        return;

    const struct {
        const char* name;
        double value;
    } readings[] = {
        {"momentary loudness", an.momentary},
        {"short-term loudness", an.shortTerm},
        {"integrated loudness", an.integrated},
        {"momentary Leq(m)", an.momentaryLeqm},
        {"short-term Leq(m)", an.shortTermLeqm},
        {"Leq(m)", an.leqm},
        {"loudness range", an.range},
        {"true peak", an.truePeakMax},
        {"correlation", an.total},
        {"balance", an.balanceDb},
        {"width", an.widthDb},
    };

    for (const auto& r : readings)
        if (!std::isfinite(r.value)) {
            readingBad = true;
            bn::logError(bn::LogKind::error, "meter",
                         std::string("the ") + r.name +
                             " reading is not a number (invalid samples from the DAW, or a Binocular bug)");
            return;
        }
}

// ---- one frame

// Why paint is wrapped (2026-12-14, PR 1): an exception while drawing would end the DAW; now the frame is skipped
// and the error log notes it once.
void BinocularEditor::paint(juce::Graphics& g) {
    const auto note = [this](const std::string& what) {
        if (!paintFailed)
            bn::logError(bn::LogKind::bug, "window", "an unexpected exception while drawing" + what);
        paintFailed = true;
    };
    try {
        paintFrame(g);
    } catch (const std::exception& e) {
        note(std::string(": ") + e.what());
    } catch (...) {
        note({});
    }
}

// The layout for the current size, then every part of the window from back to front. Each part registers its clickable
// areas as it draws; at the end they replace the last frame's areas.
void BinocularEditor::paintFrame(juce::Graphics& g) {
    // the time since the last frame (meters fall back by time, not by frame count)
    const double now = juce::Time::getMillisecondCounterHiRes();
    frameDt = lastFrame > 0 ? juce::jlimit(1.0 / 120, 0.1, (now - lastFrame) / 1000.0) : 1.0 / 60;
    lastFrame = now;

    th.set(!proc.isOn(bn::pTheme), proc.isOn(bn::pColors), proc.choice(bn::pLook));
    layOut();
    fonts.set(usc);
    findHover();
    if (!listFits(listOpen))
        listOpen = List::none;
    shown = bn::shownLoudness(an, target());
    verdict = bn::judge(an, target(), th, measuringNow(), proc.isOn(bn::pMeasure));
    spec = bn::checkSpec(an, target());

    hits.clear();
    const float scale = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    bn::Canvas c{g, 1.0f / scale, textWidths};
    c.colour(th.bg);
    g.fillAll();
    drawHeader(c);
    drawStrip(c);
    drawPage(c);
    drawList(c);
    if (helpOpen)
        drawHelp(c);
    if (settingsOpen)
        drawSettings(c);
    drawFooter(c);
    drawStatus(c);
    lastHits.swap(hits);
}

// the display with the current page, and what belongs below it
void BinocularEditor::drawPage(bn::Canvas& c) {
    c.card(ux(16), uy(dTop), fullWidth(), dH * usc, 10 * usc, th.panel, th.line);
    if (page() == Page::loudness) {
        drawLoudness(c);
        return;  // the loudness page keeps its controls in its top bar
    }
    if (page() != Page::goniometer)
        drawBands(c);
    else if (an.channels >= 6)  // 5.1 and 7.1 (2026-12-16)
        drawVectorscope(c);
    else
        drawGoniometer(c);
    drawTotal(c);
    drawControls(c);
}

// The scale that fits the 680 x 520 base into the window; the rest goes to the display. Then where the parts sit
// (units). The readings strip runs from 52 to 96 on every page; the display starts below.
// Band pages: the controls box ends at 470 (104 units high, folded 26); the total bar sits 19 units above it.
// Loudness: the display reaches down to 470 (its own controls are the bar on its top).
// 2026-12-16 (Bernd's wish "a collapsible settings section, so the main view stays calm"): folded controls give
// their room to the display. Rejected: hiding the controls completely (the time offset and the polarity are
// readings, so the folded row keeps them in one line).
void BinocularEditor::layOut() {
    const float w = (float)getWidth(), h = (float)getHeight();
    usc = juce::jmax(0.5f, juce::jmin(w / 680, h / 520));
    ex = juce::jmax(0.0f, h / usc - 520);
    wx = juce::jmax(0.0f, std::floor(w / usc - 680));
    ox = std::floor((w - (680 + wx) * usc) / 2);

    if (page() == Page::loudness) {
        dH = 470 + ex - dTop;
        return;
    }
    cH = controlsShown() ? 104.0f : 26.0f;
    cTop = 470 + ex - cH;
    totalY = cTop - 19;
    dH = totalY - 9 - dTop;
}

// ---- the pointer

// what the pointer is over; a knob being dragged stays lit
void BinocularEditor::findHover() {
    altDown = juce::ModifierKeys::currentModifiers.isAltDown();
    hover = dragId == 0 ? hitAt(mousePos) : dragId == hSelectivity ? (int)hBands : dragId;
}

// which registered area lies under a point (areas of the last frame); what is drawn later lies on top
int BinocularEditor::hitAt(juce::Point<float> p) const {
    for (auto h = lastHits.rbegin(); h != lastHits.rend(); ++h)
        if (h->round ? p.getDistanceFrom(h->r.getCentre()) <= h->r.getWidth() / 2 : h->r.contains(p))
            return h->id;
    return hNone;
}

// ---- helpers for files and messages

// the plug-in format, for the log ("VST3", "AU", "CLAP" ...)
std::string BinocularEditor::formatName() const {
    return juce::AudioProcessor::getWrapperTypeDescription(proc.wrapperType);
}

std::string BinocularEditor::hostName() {
    return juce::PluginHostType().getHostDescription();
}

// where files are suggested to go: the desktop, or the documents when there is no desktop
juce::File BinocularEditor::desktopFolder() {
    const auto desktop = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);
    return desktop.isDirectory() ? desktop : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
}

// a message the user has to see, with an OK button
void BinocularEditor::showProblem(const juce::String& text) {
    juce::NativeMessageBox::showForOptionsAsync(
        juce::MessageBoxOptions::makeOptionsOk(juce::MessageBoxIconType::WarningIcon, "Binocular", text), [](int) {});
}
