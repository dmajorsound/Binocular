// =====================================================================================================================
//  Binocular - PluginEditor.cpp
//
//  The window, drawn by hand. In the order of this file:
//
//    Fonts and helpers     the embedded fonts, number formatting, the loudness targets, timecode
//    Window                construction, size, the frame loop (paint), hit testing
//    Header                power, name, format tag, tabs, settings, help, theme
//    Readings strip        momentary, short-term, integrated and the verdict, on every page
//    Display pages         correlation / mono loss (drawBands), goniometer, 5.1 vectorscope, loudness
//    Below the display     the total correlation bar, the controls (knobs and buttons), drop-down lists
//    Help, footer, status  the help and settings panels, version and update note, the status line
//    Mouse and keys        clicks, drags, the mouse wheel, keyboard shortcuts, the update menu
//
//  Layout: every position is in units of the 680 x 520 base window. ux() and uy() turn units into pixels; usc is the
//  scale, wx and ex the extra width and height of a larger window (they go to the display).
// =====================================================================================================================

#include "PluginEditor.h"
#include "Mark.h"
#include "UpdateCheck.h"
#include "ErrorLog.h"
#include "BinaryData.h"
#include <cstring>
#include <map>

using bn::Analyzer;
using bn::Theme;
using juce::String;

// the footer's version line and the manual's address
static const char* kVersionText = "V " JucePlugin_VersionString " - developed with AI assistance";
static const char* kManualUrl = "https://dmajorsound.com/software/binocular/manual.html";

// =====================================================================================================================
//  Fonts and helpers
// =====================================================================================================================

// One embedded font face at an em size. The typefaces are created once and shared by every window.
juce::Font bn::Fonts::make(const char* face, float em) {
    struct Face {
        const char* name;
        const char* data;
        int size;
        float heightScale;
    };

    // 2026-12-19 (Bernd: "Typo auf nicht A.I. look ändern"): Atkinson Hyperlegible Next for words and Atkinson
    // Hyperlegible Mono for numbers replace Mulish and Red Hat Mono. Atkinson was drawn for the Braille Institute so
    // that similar characters (1 l I, 0 O, 6 8) stay apart, which suits a meter read at a glance in a dark room.
    // Bernd chose it from rendered comparisons of Mulish, Barlow, IBM Plex, B612, Overpass, Fira Sans, Saira and
    // Atkinson. Rejected: B612 (gap after the decimal point), Saira (too small at small sizes), Barlow, IBM Plex,
    // Overpass and Fira (fine, but Bernd preferred Atkinson). FabFilter's own font is not public, so not an option.
    // The height scale is (ascent + descent) / units per em of each font file (hhea table), 1.3 for both.
    static const Face faces[] = {
        {"Atkinson", BinaryData::AtkinsonHyperlegibleNextRegular_ttf,
         BinaryData::AtkinsonHyperlegibleNextRegular_ttfSize, 1.3f},
        {"Atkinson SemiBold", BinaryData::AtkinsonHyperlegibleNextSemiBold_ttf,
         BinaryData::AtkinsonHyperlegibleNextSemiBold_ttfSize, 1.3f},
        {"Atkinson Bold", BinaryData::AtkinsonHyperlegibleNextBold_ttf,
         BinaryData::AtkinsonHyperlegibleNextBold_ttfSize, 1.3f},
        {"Atkinson Mono", BinaryData::AtkinsonHyperlegibleMonoMedium_ttf,
         BinaryData::AtkinsonHyperlegibleMonoMedium_ttfSize, 1.3f},
        {"Atkinson Mono SemiBold", BinaryData::AtkinsonHyperlegibleMonoSemiBold_ttf,
         BinaryData::AtkinsonHyperlegibleMonoSemiBold_ttfSize, 1.3f},
    };
    static std::map<std::string, juce::Typeface::Ptr> loaded;
    for (const auto& f : faces) {
        if (std::strcmp(f.name, face) != 0)
            continue;
        auto& tf = loaded[f.name];
        if (tf == nullptr)
            tf = juce::Typeface::createSystemTypefaceFor(f.data, (size_t)f.size);
        // JUCE sizes a font by ascent + descent; the sizes here are em sizes
        return juce::Font(juce::FontOptions(tf).withHeight(juce::jmax(1.0f, em * f.heightScale)));
    }
    return juce::Font(juce::FontOptions(em));
}

// every font of the window at the current scale (sizes in layout units; see Look.h)
//
// The smallest texts (scales, meter names, small capitals, notes) never go below 6.5 pixels. 2026-12-18 (Bernd:
// "better scalability"): at the Small size (0.75) they came out at 5 to 6 pixels, hard to read on a screen without
// Retina. 6.5 keeps them readable and still fits their places (checked on every page at Small; at Medium and above
// the floor does nothing). Rejected: a larger floor (labels of the meter scales would meet their neighbors).
void bn::Fonts::set(float usc) {
    const auto atLeast = [usc](float units) {
        return juce::jmax(6.5f, units * usc);
    };
    title = make("Atkinson Bold", 17 * usc);
    body = make("Atkinson", 9.5f * usc);
    axis = make("Atkinson Mono", atLeast(7.5f));
    valueSmall = make("Atkinson Mono SemiBold", 10 * usc);
    value = make("Atkinson Mono SemiBold", 13 * usc);
    tabOn = make("Atkinson SemiBold", 9.5f * usc);
    label = make("Atkinson SemiBold", 9 * usc);
    note = make("Atkinson", atLeast(8.5f));
    small = make("Atkinson", 9 * usc);
    tiny = make("Atkinson", atLeast(8));
    knobValue = make("Atkinson Mono", 9.5f * usc);
    helpTitle = make("Atkinson Bold", 14 * usc);
    help = make("Atkinson SemiBold", 11 * usc);
    meter = make("Atkinson Mono", atLeast(7));
    valueTiny = make("Atkinson Mono SemiBold", 9 * usc);
    valueHuge = make("Atkinson Mono SemiBold", 27 * usc);
    valueLarge = make("Atkinson Mono SemiBold", 20 * usc);
    caps = make("Atkinson SemiBold", atLeast(7.5f));
    caps.setExtraKerningFactor(0.12f);
}

// a correlation value with its sign and two decimals ("+0.85", "-0.30", "0.00")
static String signedValue(double v) {
    if (std::fabs(v) < 0.005)
        return "0.00";
    return (v > 0 ? "+" : "-") + String(std::fabs(v), 2);
}

// a frequency as a person reads it: "63.0 Hz", "250 Hz", "2.50 kHz"
static String frequency(double f) {
    if (f < 100)
        return String(f, 1) + " Hz";
    if (f < 1000)
        return String((int)std::floor(f + 0.5)) + " Hz";
    return String(f / 1000, 2) + " kHz";
}

// a reading with one decimal ("-23.4")
static String oneDecimal(double v) {
    return String(v, 1);
}

// ---------------------------------------------------------------------------------------------------------------------
//  Loudness targets (delivery specs)
// ---------------------------------------------------------------------------------------------------------------------

// The targets are in Targets.h (2026-12-16: moved there, unchanged, so the spec check and the loudness report judge
// with the same table as this window).
using bn::kTargetOrder;
using bn::kTargets;
using bn::Target;
// the names in the drop-down lists
static const char* kFpsNames[6] = {"23.976", "24", "25", "29.97 DF", "29.97", "30"};
static const char* kDownmixNames[3] = {"ITU-R BS.775", "Modern", "Manual"};
static const char* kStartNames[3] = {"00:00:00:00", "01:00:00:00", "10:00:00:00"};

// The DAW position as timecode at the chosen rate, plus a start hour (01:00:00:00 and 10:00:00:00 are common
// programme starts). 29.97 drop frame is counted as SMPTE ST 12 does it: frame numbers 0 and 1 are skipped at the
// start of every minute, except every tenth minute, so the timecode stays with the clock.
static String timecode(double secs, int fps, int start) {
    const bool neg = secs < 0;
    secs = std::fabs(secs);
    static const double rate[6] = {24000.0 / 1001, 24, 25, 30000.0 / 1001, 30000.0 / 1001, 30};
    static const int base[6] = {24, 24, 25, 30, 30, 30};
    long long f = (long long)std::floor(secs * rate[fps] + 0.0001);
    if (fps == 3) {  // drop frame: frame numbers 0 and 1 are skipped every minute except every tenth
        const long long d = f / 17982, m = f % 17982;
        f += 18 * d + (m > 1 ? 2 * ((m - 2) / 1798) : 0);
    }
    const int b = base[fps];
    const int hh = (int)(f / (3600LL * b)) + (start == 1 ? 1 : start == 2 ? 10 : 0);
    return String(neg ? "-" : "") + String::formatted(fps == 3 ? "%02d:%02d:%02d;%02d" : "%02d:%02d:%02d:%02d", hh % 24,
                                                      (int)(f / (60LL * b) % 60), (int)(f / b % 60), (int)(f % b));
}

// the history spans and the measuring modes, as the lists show them
static const char* kSpanNames[7] = {"1 min", "5 min", "15 min", "30 min", "1 h", "2 h", "5 h"};
static const char* kMeasureNames[3] = {"Always", "Playback", "Timecode"};

// =====================================================================================================================
//  Window
// =====================================================================================================================

// The window size presets (Settings, Window size): 0.75, 1, 1.5 and 2 times the 680 x 520 base, so every text and
// line keeps its proportions exactly. XL added 2026-12-18 (Bernd: "better scalability"; the idea of S / M / L / XL
// sizes was in the concept notes since 2026-12-10): for a large screen at the mixing position or a 4K monitor.
static const int kSizes[4][2] = {{510, 390}, {680, 520}, {1020, 780}, {1360, 1040}};
static const int kMinW = 510, kMinH = 390;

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
    setResizeLimits(kMinW, kMinH, 4000, 3000);
    setSize(juce::jlimit(kMinW, 4000, p.editorW.load()), juce::jlimit(kMinH, 3000, p.editorH.load()));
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

// the frame clock: about 60 frames per second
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
        double v;
    } readings[] = {
        {"momentary loudness", an.momentary},
        {"short-term loudness", an.shortTerm},
        {"integrated loudness", an.integrated},
        {"loudness range", an.range},
        {"true peak", an.truePeakMax},
        {"correlation", an.total},
        {"balance", an.balanceDb},
        {"width", an.widthDb},
    };

    for (const auto& r : readings)
        if (!std::isfinite(r.v)) {
            readingBad = true;
            bn::logError(bn::LogKind::error, "meter",
                         std::string("the ") + r.name +
                             " reading is not a number (invalid samples from the DAW, or a Binocular bug)");
            return;
        }
}

// the plug-in format, for the log ("VST3", "AU", "CLAP" ...)
std::string BinocularEditor::formatName() const {
    return juce::AudioProcessor::getWrapperTypeDescription(proc.wrapperType);
}

// which registered area lies under a point (areas of the last frame)
int BinocularEditor::hitAt(juce::Point<float> p) const {
    int id = 0;
    for (const auto& h : lastHits) {
        const bool in = h.round ? p.getDistanceFrom(h.r.getCentre()) <= h.r.getWidth() / 2 : h.r.contains(p);
        if (in)
            id = h.id;  // what is drawn later lies on top
    }
    return id;
}

// One frame: the layout for the current size, then every part of the window from back to front. Each part registers
// its clickable areas as it draws; at the end they replace the last frame's areas.
// Why paint is wrapped (2026-12-14, PR 1): an exception while drawing would end the DAW; now the frame is skipped
// and the error log notes it once.
void BinocularEditor::paint(juce::Graphics& g) {
    try {
        paintFrame(g);
    } catch (const std::exception& e) {
        if (!paintFailed)
            bn::logError(bn::LogKind::bug, "window", std::string("an unexpected exception while drawing: ") + e.what());
        paintFailed = true;
    } catch (...) {
        if (!paintFailed)
            bn::logError(bn::LogKind::bug, "window", "an unexpected exception while drawing");
        paintFailed = true;
    }
}

void BinocularEditor::paintFrame(juce::Graphics& g) {
    // ---- time since the last frame (meters fall back by time, not by frame count)
    const double now = juce::Time::getMillisecondCounterHiRes();
    frameDt = lastFrame > 0 ? juce::jlimit(1.0 / 120, 0.1, (now - lastFrame) / 1000.0) : 1.0 / 60;
    lastFrame = now;
    th.set(proc.get(bn::pTheme) < 0.5, proc.get(bn::pColors) >= 0.5, (int)std::floor(proc.get(bn::pLook) + 0.5));

    // ---- layout: the scale that fits the 680 x 520 base into the window; the rest goes to the display
    const float w = (float)getWidth(), h = (float)getHeight();
    usc = juce::jmax(0.5f, juce::jmin(w / 680, h / 520));
    ex = juce::jmax(0.0f, h / usc - 520);
    wx = juce::jmax(0.0f, std::floor(w / usc - 680));
    ox = std::floor((w - (680 + wx) * usc) / 2);
    fonts.set(usc);

    // ---- what the pointer is over, and lists that no longer belong to the page
    altDown = juce::ModifierKeys::currentModifiers.isAltDown();
    hover = hitAt(mousePos);
    if (dragId)
        hover = dragId == hSelectivity ? (int)hBands : dragId;  // a knob being dragged stays lit
    if (((listOpen >= 1 && listOpen <= 4) || listOpen == 6) && proc.get(bn::pView) < 2.5)
        listOpen = 0;
    if (listOpen == 5 && !downmixShown())
        listOpen = 0;
    if (listOpen && listOpen != 4 && proc.get(bn::pControls) >= 0.5)
        listOpen = 0;  // the bar with their boxes is folded away
    hits.clear();

    // ---- where the parts sit (units). The readings strip runs from 52 to 96 on every page; the display starts below.
    // Band pages: the controls box ends at 470 (104 units high, folded 26); the total bar sits 19 units above it.
    // Loudness: the display reaches down to 470 (its own controls are the bar on its top).
    // 2026-12-16 (Bernd's wish "a collapsible settings section, so the main view stays calm"): folded controls give
    // their room to the display. Rejected: hiding the controls completely (the time offset and the polarity are
    // readings, so the folded row keeps them in one line).
    const int view = (int)std::floor(proc.get(bn::pView) + 0.5);
    dTop = 104;
    if (view == 3) {
        dH = 470 + ex - dTop;
    } else {
        cH = controlsShown() ? 104.0f : 26.0f;
        cTop = 470 + ex - cH;
        totalY = cTop - 19;
        dH = totalY - 9 - dTop;
    }

    // ---- drawing, from back to front
    const float scale = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    bn::Canvas c{g, 1.0f / scale};
    c.colour(th.bg);
    g.fillAll();
    drawHeader(c);
    computeVerdicts();
    drawStrip(c);

    // the display panel
    c.colour(th.panel);
    c.box(ux(16), uy(dTop), (648 + wx) * usc, dH * usc, 10 * usc);
    c.colour(th.line);
    c.frame(ux(16), uy(dTop), (648 + wx) * usc, dH * usc, 10 * usc);
    if (view <= 1)
        drawBands(c);
    else if (view == 2) {
        if (an.channels >= 6)  // 5.1 and 7.1 (2026-12-16)
            drawVectorscope(c);
        else
            drawGoniometer(c);
    } else
        drawLoudness(c);

    // (switched off or held: the "Paused" / "Held" tag sits in the readings strip, the same place on every page;
    // 2026-12-16, before it moved from page to page over the display)
    if (view != 3)
        drawTotal(c);
    drawControls(c);
    drawList(c);
    drawHelp(c);
    drawSettings(c);
    drawFooter(c);
    drawStatus(c);
    lastHits = hits;
}

// =====================================================================================================================
//  Header
// =====================================================================================================================

// Power button, the name and tagline, the format tag (Stereo / 5.1), the page tabs, the theme switch and help.
void BinocularEditor::drawHeader(bn::Canvas& c) {
    const bool frozen = proc.get(bn::pFreeze) >= 0.5;
    // On / off: a round power button. On (blue): the meter runs. Off: it keeps the last picture.
    // The audio always passes, either way.
    const float px = ux(28), py = uy(26), pr = 11 * usc;
    addHitCircle(hPower, px, py, pr + 3 * usc);
    c.colour(!frozen ? th.accent : (hover == hPower ? th.text : th.dim));
    c.ring(px, py, pr, 1.6f * usc);
    c.arc(px, py, 6 * usc, 0.55f, 5.73f, 1.6f * usc);
    c.line(px, py - 7.5f * usc, px, py - 1 * usc, 1.6f * usc);
    // the Binocular mark: two rings, blue and mint like the meter
    c.colour(th.blue);
    c.ring(ux(54), uy(26), 7.5f * usc, 1.8f * usc);
    c.colour(th.mint);
    c.ring(ux(63), uy(26), 7.5f * usc, 1.8f * usc);
    c.colour(th.text);
    c.textL(fonts.title, "Binocular", ux(78), uy(3.9f) + fonts.title.getHeight() / 2);
    c.colour(th.muted);
    // the tagline "Mmm…etering!" (the string is split after the "…" so the "e" is not read as part of the hex escape)
    c.textL(fonts.body,
            String::fromUTF8("Mmm\xe2\x80\xa6"
                             "etering!"),
            ux(79), uy(26.45f) + fonts.body.getHeight() / 2);

    // views: one segmented control
    const int view = (int)std::floor(proc.get(bn::pView) + 0.5);
    c.colour(th.panel);
    c.box(ux(190), uy(12), 294 * usc, 28 * usc, 14 * usc);
    c.colour(th.line);
    c.frame(ux(190), uy(12), 294 * usc, 28 * usc, 14 * usc);
    static const char* tabs[4] = {"Correlation", "Mono loss", "Goniometer", "Loudness"};
    static const int tabIds[4] = {hTabCorr, hTabMono, hTabGonio, hTabLoud};
    for (int k = 0; k < 4; k++) {
        const float sx = ux(193 + k * 72.0f);
        addHit(tabIds[k], sx, uy(15), 72 * usc, 22 * usc);
        if (view == k) {
            c.colour(th.accent);
            c.box(sx, uy(15), 72 * usc, 22 * usc, 11 * usc);
            c.colour(th.accentText);
            c.textC(fonts.tabOn, tabs[k], sx + 36 * usc, uy(26.5f));
        } else {
            if (hover == tabIds[k]) {
                c.colour(th.hover);
                c.box(sx, uy(15), 72 * usc, 22 * usc, 11 * usc);
            }
            c.colour(hover == tabIds[k] ? th.text : th.muted);
            c.textC(fonts.body, tabs[k], sx + 36 * usc, uy(26.5f));
        }
    }

    const float wp = wx * usc;
    {
        // the format Binocular found on this track, as a small tag after the name
        const String tag = an.channels == 8 ? "7.1" : an.channels == 6 ? "5.1" : "Stereo";
        // (after the tagline, so it never meets the tabs)
        const float tagX = ux(79) +
                           bn::Canvas::width(fonts.body, String::fromUTF8("Mmm\xe2\x80\xa6"
                                                                          "etering!")) +
                           7 * usc;
        const float tagW = bn::Canvas::width(fonts.tiny, tag) + 12 * usc,
                    tagY = uy(26.45f) + fonts.body.getHeight() / 2;
        c.colour(th.accent2);
        c.box(tagX, tagY - 6.5f * usc, tagW, 13 * usc, 6.5f * usc);
        c.colour(th.accent2Text);
        c.textC(fonts.tiny, tag, tagX + tagW / 2, tagY);
        addHit(hSurroundTag, tagX, tagY - 6.5f * usc, tagW, 13 * usc);
    }
    // settings: a gear, left of help. 2026-12-16 (Bernd's wish): the window size, the look (high contrast, dark room),
    // the colors and the DAW transport live in one panel, so the main view stays calm. Rejected: buttons for them in
    // the header (too many small things next to the tabs) and in the help panel (help is for reading, not settings).
    {
        const float gx = ux(598) + wp, gy = uy(26);
        addHitCircle(hSettings, gx, gy, 12 * usc);
        c.colour(settingsOpen ? th.accent : (hover == hSettings ? th.hover : th.panel));
        c.disc(gx, gy, 11 * usc);
        if (!settingsOpen) {
            c.colour(th.line);
            c.ring(gx, gy, 11 * usc, c.hair);
        }
        c.colour(settingsOpen ? th.accentText : (hover == hSettings ? th.text : th.muted));
        c.ring(gx, gy, 3.6f * usc, 1.5f * usc);
        for (int i = 0; i < 8; i++) {  // eight teeth around the ring
            const float a = i * 0.7854f;
            c.line(gx + std::sin(a) * 4.8f * usc, gy - std::cos(a) * 4.8f * usc, gx + std::sin(a) * 6.9f * usc,
                   gy - std::cos(a) * 6.9f * usc, 2.0f * usc);
        }
    }

    // help: a round "?"
    const float qx = ux(627) + wp, qy = uy(26);
    addHitCircle(hHelp, qx, qy, 12 * usc);
    c.colour(helpOpen ? th.accent : (hover == hHelp ? th.hover : th.panel));
    c.disc(qx, qy, 11 * usc);
    if (!helpOpen) {
        c.colour(th.line);
        c.ring(qx, qy, 11 * usc, c.hair);
    }
    c.colour(helpOpen ? th.accentText : (hover == hHelp ? th.text : th.muted));
    c.textC(fonts.help, "?", qx + 0.5f * usc, qy);

    // theme: dark = a crescent moon, light = a sun
    const float tx = ux(656) + wp, ty = uy(26);
    addHitCircle(hTheme, tx, ty, 12 * usc);
    c.colour(hover == hTheme ? th.text : th.muted);
    if (th.dark) {
        c.disc(tx, ty, 8 * usc);
        c.colour(th.bg);
        c.disc(tx + 4 * usc, ty - 3 * usc, 8 * usc);
    } else {
        c.ring(tx, ty, 4.2f * usc, 1.4f * usc);
        for (int i = 0; i < 8; i++) {
            const float a = i * 0.7854f;
            c.line(tx + std::sin(a) * 6.6f * usc, ty - std::cos(a) * 6.6f * usc, tx + std::sin(a) * 9 * usc,
                   ty - std::cos(a) * 9 * usc, 1.4f * usc);
        }
    }
}

// =====================================================================================================================
//  Readings strip
// =====================================================================================================================

// The readings strip under the header, the same on every page: momentary, short-term and integrated loudness in large
// numbers, the "Paused" / "Held" tag, and at the right the verdict against the target.
// Why (2026-12-16, Bernd's wish "larger, clearer numbers, the key values Momentary, Short-term and Integrated always
// visible"): before, the loudness numbers were only on the loudness page, momentary and short-term even only in its
// small bottom line; while watching the correlation the loudness was out of sight. Now they never move, whatever page
// is open, and are readable from the mixing position. Rejected: the numbers in the header (no room next to the tabs
// for numbers this large) and a fourth reading (true peak) in the strip (it has its own place on the loudness page;
// three numbers stay easy to read at a glance).
// The right end is kept for the verdict: dot, words and the distance to the target; the target profiles (their own
// traffic light) can take this place.
void BinocularEditor::drawStrip(bn::Canvas& c) {
    const float wp = wx * usc;
    const float x = ux(16), y = uy(52), w = (648 + wx) * usc, h = 44 * usc;
    c.colour(th.panel);
    c.box(x, y, w, h, 10 * usc);
    c.colour(th.line);
    c.frame(x, y, w, h, 10 * usc);

    const Target& tg = bn::targetAt((int)std::floor(proc.get(bn::pTarget) + 0.5));
    const bool still = paused();
    const bool live = an.measuring && !still;
    const float labelY = y + 11 * usc, valueY = y + 29 * usc;

    // ---- the three numbers, each with a dot in its color against the target
    struct Reading {
        const char* label;
        double v;
        juce::uint32 dot;
    };

    const Reading rd[3] = {
        {"MOMENTARY", an.momentary, th.loudness(an.momentary, tg.lufs, tg.tol)},
        {"SHORT-TERM", an.shortTerm, th.loudness(an.shortTerm, tg.lufs, tg.tol)},
        {"INTEGRATED", an.integrated, an.integrated <= -70 || useDialogNow ? th.dim : verdictColour[0]},
    };
    const float colX[3] = {ux(32), ux(158), ux(284)};
    for (int k = 0; k < 3; k++) {
        const bool has = rd[k].v > -70;
        const float px = colX[k];
        addHit(hStrip0 + k, px - 8 * usc, y, 120 * usc, h);
        c.colour(has ? rd[k].dot : th.dim, k < 2 && !live ? 0.5f : 1.0f);
        c.disc(px + 2.5f * usc, labelY, 2.5f * usc);
        c.colour(hover == hStrip0 + k ? th.text : th.dim);
        c.textL(fonts.caps, rd[k].label, px + 9 * usc, labelY);
        const String vs = has ? oneDecimal(rd[k].v) : String("--");
        // momentary and short-term follow the audio: while nothing is measured they step back (muted)
        c.colour(!has ? th.dim : k < 2 && !live ? th.muted : th.text);
        c.textL(fonts.valueHuge, vs, px - 1 * usc, valueY);
        c.colour(th.dim);
        c.textL(fonts.tiny, "LUFS", px + bn::Canvas::width(fonts.valueHuge, vs) + 4 * usc, valueY + 5 * usc);
    }

    // ---- switched off or held by the transport: a tag, always in this place
    if (still) {
        const bool held = proc.get(bn::pFreeze) < 0.5;  // not switched off, so the DAW transport holds it
        const String t = held ? "Held" : "Paused";
        const float tw = bn::Canvas::width(fonts.tabOn, t) + 20 * usc, tx = ux(410), ty = y + (44 - 18) / 2.0f * usc;
        addHit(hPausedTag, tx, ty, tw, 18 * usc);
        c.colour(th.accent);
        c.box(tx, ty, tw, 18 * usc, 9 * usc);
        c.colour(th.accentText);
        c.textC(fonts.tabOn, t, tx + tw / 2, ty + 9 * usc);
    }

    // ---- the verdict, right-aligned: target name, then the words and the distance
    const float right = ux(650) + wp;
    const String head = verdictHead, detail = verdictShort;
    const float hw = bn::Canvas::width(fonts.tabOn, head), dw = bn::Canvas::width(fonts.valueSmall, detail);
    const float vw = juce::jmax(hw, dw);
    addHit(hVerdict, right - vw - 16 * usc, y, vw + 16 * usc, h);
    c.colour(verdictColour[0]);
    c.disc(right - vw - 9 * usc, labelY + 1 * usc, 3.5f * usc);
    c.colour(th.text);
    c.textR(fonts.tabOn, head, right, labelY + 1 * usc);
    c.colour(verdictColour[0] == th.dim ? th.dim : th.muted);
    c.textR(fonts.valueSmall, detail, right, valueY + 1 * usc);
    c.colour(th.dim);
    c.textR(fonts.tiny, tg.name, right - vw - 18 * usc, labelY + 1 * usc);

    // ---- the spec traffic light, left of the verdict: the whole check of the loudness page in one lamp
    // 2026-12-18 (Bernd: "improve the interface further"; the place was kept free for it on 2026-12-16): the verdict
    // judges the programme loudness only; the lamp adds true peak, range and the spec's maxima (bn::checkSpec, the
    // same rules as the spec panel and the report), so a red true peak is seen on every page too. Three small lamps
    // like a traffic light, only the one that applies lit, read without colour as well (its position).
    // Rejected: one coloured dot (with red-green colour blindness only its position tells), and the light's name in
    // words (the verdict next to it is already words).
    {
        const bn::SpecResult spec = bn::checkSpec(an, tg);
        const float lx = right - vw - 18 * usc - bn::Canvas::width(fonts.tiny, tg.name) - 26 * usc;
        const float ly = y + h / 2, r = 3.6f * usc, step = 9.5f * usc;
        const bn::Light lit = spec.overall;
        addHit(hSpecLight, lx - 2 * r - 6 * usc, y, 3 * step + 12 * usc, h);
        c.colour(th.panel2);
        c.box(lx - 2 * step - r - 4 * usc, ly - r - 4 * usc, 2 * step + 2 * r + 8 * usc, 2 * r + 8 * usc, r + 4 * usc);
        c.colour(th.line);
        c.frame(lx - 2 * step - r - 4 * usc, ly - r - 4 * usc, 2 * step + 2 * r + 8 * usc, 2 * r + 8 * usc,
                r + 4 * usc);
        const bn::Light order[3] = {bn::Light::red, bn::Light::amber, bn::Light::green};
        const juce::uint32 cols[3] = {th.red, th.warn, th.mint};
        for (int k = 0; k < 3; k++) {
            const float cx = lx - (2 - k) * step;
            if (lit == order[k]) {
                c.colour(cols[k]);
                c.disc(cx, ly, r);
            } else {
                c.colour(th.dim, 0.35f);
                c.disc(cx, ly, r * 0.7f);
            }
        }
        c.colour(hover == hSpecLight ? th.text : th.dim);
        c.textR(fonts.caps, "SPEC", lx - 2 * step - r - 10 * usc, ly);
        specLight = lit;
    }
}

// =====================================================================================================================
//  Display pages
// =====================================================================================================================

// Correlation and mono loss: one bar per band, colored by its correlation (mint in phase, coral / red out of phase,
// faded when the band is quiet). Correlation runs from +1 at the top to -1 at the bottom; mono loss from 0 dB at the
// top down to the chosen range. Held lows show as short lines, the hovered band is highlighted, an optional reference
// curve shows a captured earlier state. In 5.1 the downmix row sits on top.
void BinocularEditor::drawBands(bn::Canvas& c) {
    const bool mono = proc.get(bn::pView) >= 0.5;
    const float gx = ux(46), gw = (608 + wx) * usc, gy = uy(dTop + 10), gh = (dH - 36) * usc;
    const bool dmx = downmixShown();
    const float top = mono || dmx ? 26 * usc : 0;  // room on top for the range button and the downmix
    const double rangeDb = proc.get(bn::pRange) < 0.5 ? 24 : proc.get(bn::pRange) < 1.5 ? 48 : 96;
    auto map = [&](double v) {
        return mono ? gy + top + (gh - top) * (float)juce::jlimit(0.0, 1.0, -v / rangeDb)
                    : gy + top + (gh - top) * (float)(1 - v) / 2;
    };
    // a faint red ground where the mono sum loses level: below 0 / below -3 dB
    const float redTop = mono ? map(-3) : map(0);
    c.colour(th.red, th.dark ? 0.035f : 0.03f);
    c.rect(gx, redTop, gw, gy + gh - redTop);
    // grid and scale: five marks. Mono loss 24 dB: 0 -3 -6 -12 -24, 48 dB: 0 -6 -12 -24 -48, 96 dB: 0 -12 -24 -48 -96
    for (int k = 0; k < 5; k++) {
        double v;
        String lab;
        if (mono) {
            v = k == 0 ? 0 : -(rangeDb / 8) * std::pow(2.0, k - 1);
            lab = v == 0 ? String("0 dB") : String((int)v);
            c.colour(v == -3 ? th.line : th.grid);
        } else {
            v = 1 - k * 0.5;
            static const char* labs[5] = {"+1", "+0.5", "0", "-0.5", "-1"};
            lab = labs[k];
            c.colour(k == 2 ? th.line : th.grid);
        }
        const float y = map(v);
        c.hline(gx, y, gw);
        c.colour(th.dim);
        c.textR(fonts.axis, lab, ux(40), y);
    }
    // frequency grid
    const double lfr = std::log(an.highHz / an.lowHz);
    static const int freqs[10] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    for (int f : freqs) {
        if (f > an.highHz * 1.001)
            continue;
        const float x = gx + gw * (float)(std::log(f / an.lowHz) / lfr);
        c.colour(th.grid);
        c.vline(x, gy, gh);
        c.colour(th.dim);
        c.textC(fonts.axis, f < 1000 ? String(f) : String(f / 1000) + "k", x, gy + gh + 12 * usc);
    }

    // bars: color follows the correlation, height follows the view
    const int nb = an.bands;
    const float xw = gw / (float)juce::jmax(1, nb);
    const float bw = xw >= 5 * usc ? juce::jmax(1.0f, xw - 2 * usc) : juce::jmax(1.0f, xw * 0.72f);
    const float br = bw >= 4 * usc ? 1.5f * usc : 0;
    const float y0 = map(0);
    const bool hold = proc.get(bn::pHold) >= 0.5;
    hoverBand = -1;
    addHit(hBandsArea, gx, gy, gw, gh);
    if (hover == hBandsArea && juce::Rectangle<float>(gx, gy, gw, gh).contains(mousePos)) {
        hoverBand = juce::jlimit(0, nb - 1, (int)std::floor((mousePos.x - gx) / xw));
        c.colour(th.line, 0.5f);
        c.rect(gx + hoverBand * xw, gy, xw, gh);
    }
    const float holdH = juce::jmax(c.hair, 1.5f * usc);
    if (nb <= 128) {
        for (int i = 0; i < nb; i++) {
            if (!an.hasSignal[(size_t)i])
                continue;
            const float bx = gx + (i + 0.5f) * xw - bw / 2;
            const double cv = an.corr[(size_t)i];
            const double v = mono ? an.monoLoss[(size_t)i] : cv;
            const double vh = mono ? an.monoHeld[(size_t)i] : an.corrHeld[(size_t)i];
            const double a =
                juce::jlimit(0.3, 1.0, (an.level[(size_t)i] + 80) / 50);  // quiet bands fade into the panel
            const float yv = map(v);
            const float bh = juce::jmax(c.hair, std::fabs(yv - y0));
            c.colour(Theme::mix(th.panel, th.correlation(cv), a));
            c.box(bx, juce::jmin(yv, y0), bw, bh, bh >= 2 * br + 2 ? br : 0);  // very short bars stay square
            // the lowest reading held: a short line in text color
            if (hold && vh < v - (mono ? 0.5 : 0.02)) {
                c.colour(th.text, 0.85f);
                c.rect(bx, map(vh), bw, holdH);
            }
        }
    } else {
        // more bands than room for bars: one pixel column each, the worst band of a column is shown
        const int cols = juce::jmax(1, (int)std::floor(gw / c.hair));
        for (int px = 0; px < cols; px++) {
            const int b0 = (int)std::floor((double)px * nb / cols),
                      b1 = juce::jmax(b0, (int)std::floor((double)(px + 1) * nb / cols) - 1);
            double vm = 1000, hm = 1000, lm = -200, cm = 0;
            bool found = false;
            for (int i = b0; i <= b1 && i < nb; i++) {
                if (!an.hasSignal[(size_t)i])
                    continue;
                const double v = mono ? an.monoLoss[(size_t)i] : an.corr[(size_t)i];
                if (v < vm) {
                    vm = v;
                    lm = an.level[(size_t)i];
                    cm = an.corr[(size_t)i];
                }
                hm = juce::jmin(hm, mono ? an.monoHeld[(size_t)i] : an.corrHeld[(size_t)i]);
                found = true;
            }
            if (!found)
                continue;
            const float x = gx + px * c.hair, yv = map(vm);
            c.colour(Theme::mix(th.panel, th.correlation(cm), juce::jlimit(0.3, 1.0, (lm + 80) / 50)));
            c.rect(x, juce::jmin(yv, y0), c.hair, juce::jmax(c.hair, std::fabs(yv - y0)));
            if (hold && hm < vm - (mono ? 0.5 : 0.02)) {
                c.colour(th.text, 0.85f);
                c.rect(x, map(hm), c.hair, holdH);
            }
        }
    }
    // reference curve: a thin line through the band centers, broken where a band had no signal
    if (refOn && (refBands != nb || refSetup != an.setupCount))
        refOn = false;
    if (refOn) {
        c.colour(th.text, 0.75f);
        bool prev = false;
        float lx = 0, ly = 0;
        for (int i = 0; i < nb; i++) {
            if (!refValid[(size_t)i]) {
                prev = false;
                continue;
            }
            const float x = gx + (i + 0.5f) * xw, y = map(mono ? refMono[(size_t)i] : refCorr[(size_t)i]);
            if (prev)
                c.line(lx, ly, x, y, 2 * c.hair);
            lx = x;
            ly = y;
            prev = true;
        }
    }
    // range button, mono loss only: top right inside the display
    if (mono) {
        const String t = "Range " + String((int)rangeDb) + " dB";
        const float rw = bn::Canvas::width(fonts.small, t) + 20 * usc, rh = 20 * usc;
        const float rx = gx + gw - rw;
        addHit(hRange, rx, gy, rw, rh);
        button(c, rx, gy, rw, rh, false, hover == hRange, t);
    }
    if (dmx)
        drawDownmix(c, gx, gy);
}

// the 5.1 downmix row belongs to the correlation and mono loss pages of a 5.1 track
bool BinocularEditor::downmixShown() const {
    return proc.surround.load() && proc.get(bn::pView) < 1.5;
}

// The 5.1 downmix row: which downmix the band pages measure (ITU-R BS.775, Modern, Manual), with its formula, or for
// Manual three fields for the gains (drag up and down, Shift for fine steps, double-click for the default).
void BinocularEditor::drawDownmix(bn::Canvas& c, float x, float y) {
    const int mode = (int)std::floor(proc.get(bn::pDownmix) + 0.5);
    const bool manual = mode == 2;
    const float h = 20 * usc;
    c.colour(th.muted);
    // 7.1 (2026-12-16): the same row; the analyzer first folds the four surrounds to Ls / Rs (each -3 dB), the note
    // below says so
    const bool seven = an.channels == 8;
    const String head = seven ? "7.1 measured as downmix" : "5.1 measured as downmix";
    c.textL(fonts.small, head, x, y + h / 2);
    downmixBox = {x + bn::Canvas::width(fonts.small, head) + 8 * usc, y, 118 * usc, h};
    addHit(hDownmix, downmixBox.getX(), y, downmixBox.getWidth(), h);
    dropdown(c, downmixBox.getX(), y, downmixBox.getWidth(), h, hover == hDownmix || listOpen == 5,
             kDownmixNames[juce::jlimit(0, 2, mode)], fonts.small);
    float fx = downmixBox.getRight() + 14 * usc;
    if (!manual) {
        c.colour(th.dim);
        c.textL(fonts.note,
                String(mode == 0 ? "Lo = L + 0.707 C + 0.707 Ls, LFE not used"
                                 : "Lo = L + 0.707 C + 0.707 Ls + 0.316 LFE  (C, Ls/Rs -3 dB, LFE -10 dB)") +
                    (seven ? "   (Ls = 0.707 Lss + 0.707 Lrs)" : ""),
                fx, y + h / 2);
        return;
    }
    const int ids[3] = {hDmxCentre, hDmxSurround, hDmxLfe};
    const int nums[3] = {bn::pDmxCentre, bn::pDmxSurround, bn::pDmxLfe};
    const char* names[3] = {"C", "Ls/Rs", "LFE"};
    for (int k = 0; k < 3; k++) {
        const double v = proc.get(nums[k]);
        const String t = k == 2 && v <= -39.9 ? String("off") : (v > 0 ? "+" : "") + oneDecimal(v) + " dB";
        const float lw = bn::Canvas::width(fonts.small, names[k]) + 6 * usc, fw = 62 * usc;
        c.colour(th.muted);
        c.textL(fonts.small, names[k], fx, y + h / 2);
        const bool hot = hover == ids[k] || dragId == ids[k];
        addHit(ids[k], fx + lw, y, fw, h);
        c.colour(hot ? th.hover : th.panel2);
        c.box(fx + lw, y, fw, h, 6 * usc);
        c.colour(hot ? th.blue : th.line);
        c.frame(fx + lw, y, fw, h, 6 * usc);
        c.colour(th.text);
        c.textC(fonts.small, t, fx + lw + fw / 2, y + h / 2);
        fx += lw + fw + 12 * usc;
    }
}

// ---- goniometer and vectorscope: the trace is drawn straight into an image that fades a little every frame

// One anti-aliased line, one pixel wide (Xiaolin Wu), written straight into the image's pixels: fast enough for
// thousands of segments per frame, where juce::Graphics would be too slow.
static void plotLine(juce::Image::BitmapData& bd, int W, int H, juce::Colour col, double x1, double y1, double x2,
                     double y2) {
    const float ca = col.getFloatAlpha();
    auto plot = [&](int px, int py, float cov) {
        if (px < 0 || py < 0 || px >= W || py >= H || cov <= 0.0f)
            return;
        ((juce::PixelARGB*)bd.getPixelPointer(px, py))
            ->blend(col.withAlpha(juce::jlimit(0.0f, 1.0f, ca * cov)).getPixelARGB());
    };
    const bool steep = std::fabs(y2 - y1) > std::fabs(x2 - x1);
    if (steep) {
        std::swap(x1, y1);
        std::swap(x2, y2);
    }
    if (x1 > x2) {
        std::swap(x1, x2);
        std::swap(y1, y2);
    }
    const double dx = x2 - x1, dy = y2 - y1, grad = dx == 0.0 ? 1.0 : dy / dx;
    const int xs = (int)std::floor(x1 + 0.5), xe = (int)std::floor(x2 + 0.5);
    double yy = y1 + grad * (xs - x1);
    for (int x = xs; x <= xe; x++, yy += grad) {
        const int iy = (int)std::floor(yy);
        const float f = (float)(yy - iy);
        if (steep) {
            plot(iy, x, 1.0f - f);
            plot(iy + 1, x, f);
        } else {
            plot(x, iy, 1.0f - f);
            plot(x, iy + 1, f);
        }
    }
}

// The goniometer page: the stereo trace in a square in the middle (mid up, side across, rotated 45 degrees as on a
// classic scope), balance on the left, width on the right. In 5.1 the page shows the vectorscope instead.
void BinocularEditor::drawGoniometer(bn::Canvas& c) {
    const float dx = ux(16), dw = (648 + wx) * usc, dy = uy(dTop), dh = dH * usc;
    const float size = std::floor((dH - 24) * usc);
    const float cx = std::floor(dx + dw / 2), cy = std::floor(dy + dh / 2);
    const bool frozen = paused();
    const bool surround = an.channels >= 6;  // 5.1 and 7.1 (2026-12-16)
    // 5.1 is compared as a whole: its stereo downmix Lo / Ro
    const String first = surround ? "Lo" : "L";
    const String second = surround ? "Ro" : "R";
    // the trace draws into an image in screen pixels, which fades a little every frame (afterglow)
    const float scale = 1.0f / c.hair;
    const int S = juce::jmax(8, (int)std::floor(size * scale));
    if (!gonioImage.isValid() || gonioImage.getWidth() != S || gonioBg != th.panel) {
        gonioImage = juce::Image(juce::Image::ARGB, S, S, false, juce::SoftwareImageType());
        gonioImage.clear(gonioImage.getBounds(), Theme::colour(th.panel));
        gonioBg = th.panel;
    }
    const double R = S / 2.0 - 8 * usc * scale, h2 = std::floor(S / 2.0);
    {
        juce::Graphics ig(gonioImage);
        if (!frozen) {
            ig.setColour(Theme::colour(th.panel, (float)(1 - std::pow(0.7, frameDt * 30))));
            ig.fillAll();
        }
        // the scale under the trace, so a mono trace on the M axis stays visible
        ig.setColour(Theme::colour(th.grid));
        ig.drawLine((float)(h2 - R), (float)h2, (float)(h2 + R), (float)h2, 1.0f);
        ig.drawLine((float)(h2 - R * 0.7071), (float)(h2 - R * 0.7071), (float)(h2 + R * 0.7071),
                    (float)(h2 + R * 0.7071), 1.0f);
        ig.drawLine((float)(h2 + R * 0.7071), (float)(h2 - R * 0.7071), (float)(h2 - R * 0.7071),
                    (float)(h2 + R * 0.7071), 1.0f);
        ig.setColour(Theme::colour(th.line));
        ig.drawEllipse((float)(h2 - R), (float)(h2 - R), (float)(2 * R), (float)(2 * R), 1.0f);
        ig.drawEllipse((float)(h2 - R / 2), (float)(h2 - R / 2), (float)R, (float)R, 1.0f);
        ig.drawLine((float)h2, (float)(h2 - R), (float)h2, (float)(h2 + R), 1.0f);
    }
    // the samples since the last frame (at most 4096), starting at the last point of the previous frame (no gaps)
    const int write = an.gonioWrite.load(std::memory_order_acquire);
    const int mask = Analyzer::kGonioSize - 1;
    const int n = juce::jmin(4096, (write - gonioRead + Analyzer::kGonioSize) & mask) + 1;
    const int start = (write - n + Analyzer::kGonioSize) & mask;
    double pk2 = 0;
    for (int i = 0; i < n; i++) {
        const int j = (start + i) & mask;
        pk2 = juce::jmax(pk2, (double)an.gonioX[(size_t)j] * an.gonioX[(size_t)j] +
                                  (double)an.gonioY[(size_t)j] * an.gonioY[(size_t)j]);
    }
    // automatic gain: follows the loudest point, falls back slowly, at most +40 dB
    gonioPeak = juce::jmax(std::sqrt(pk2), gonioPeak * std::pow(0.96, frameDt * 30));
    const double gain = juce::jmin(100.0, 0.9 / juce::jmax(gonioPeak, 1e-9));
    if (n > 1 && !frozen) {
        juce::Image::BitmapData bd(gonioImage, juce::Image::BitmapData::readWrite);
        const juce::Colour col = Theme::colour(th.correlation(an.total), 0.85f);
        for (int pass = 0; pass < (scale >= 1.5f ? 2 : 1); pass++) {
            double lx = 0, ly = 0;
            for (int i = 0; i < n; i++) {
                const int j = (start + i) & mask;
                const double x = juce::jlimit(0.0, S - 2.0, h2 + an.gonioX[(size_t)j] * gain * R + pass);
                const double y = juce::jlimit(0.0, S - 2.0, h2 - an.gonioY[(size_t)j] * gain * R);
                if (i > 0)
                    plotLine(bd, S, S, col, lx, ly, x, y);
                lx = x;
                ly = y;
            }
        }
    }
    gonioRead = write;
    c.g.drawImage(gonioImage, juce::Rectangle<float>(cx - (float)h2 / scale, cy - (float)h2 / scale, (float)S / scale,
                                                     (float)S / scale));
    // scale labels: mid (up), side (across), left and right diagonals
    const float r = (float)R / scale;
    c.colour(th.dim);
    c.textC(fonts.label, "M", cx, cy - r - 9 * usc);
    c.textC(fonts.label, first, cx - r * 0.7071f - (first.length() > 1 ? 14 : 8) * usc, cy - r * 0.7071f - 6 * usc);
    c.textC(fonts.label, second, cx + r * 0.7071f + (second.length() > 1 ? 12 : 9) * usc, cy - r * 0.7071f - 6 * usc);
    c.textR(fonts.label, "+S", cx - r - 5 * usc, cy);
    c.textL(fonts.label, "-S", cx + r + 5 * usc, cy);
    const int gdb = (int)std::floor(20 * std::log10(gain) + 0.5);
    c.textR(fonts.note, "Auto gain " + String(gdb > 0 ? "+" : "") + String(gdb) + " dB", dx + dw - 14 * usc,
            dy + dh - 14 * usc);
    addHit(hGonio, cx - size / 2, dy, size, dh);

    // side panels: balance and width, each a value and a bar
    const float pw = 150 * usc;
    for (int k = 0; k < 2; k++) {
        const float px = k == 0 ? dx + 26 * usc : dx + dw - 26 * usc - pw;
        const float py = cy - 30 * usc;
        c.colour(th.muted);
        c.textC(fonts.label, k == 0 ? "Balance" : "Width", px + pw / 2, py);
        String v;
        double f;
        if (an.totalValid) {
            if (k == 0) {
                const double b = an.balanceDb;
                v = std::fabs(b) < 0.25 ? String("Centered")
                    : std::fabs(b) > 60 ? (b > 0 ? first : second) + " only"
                                        : (b > 0 ? first : second) + " " + oneDecimal(std::fabs(b)) + " dB";
                f = juce::jlimit(-1.0, 1.0, b / 12);
            } else {
                v = "S/M " + oneDecimal(juce::jmax(-60.0, an.widthDb)) + " dB";
                f = juce::jlimit(0.0, 1.0, (an.widthDb + 40) / 46);
            }
        } else {
            v = "--";
            f = k == 0 ? 0 : -1;
        }
        c.colour(th.text);
        c.textC(fonts.value, v, px + pw / 2, py + 20 * usc);
        const float by = py + 38 * usc, bh = 8 * usc;
        c.colour(th.panel2);
        c.box(px, by, pw, bh, 4 * usc);
        if (!th.dark) {
            c.colour(th.line);
            c.frame(px, by, pw, bh, 4 * usc);
        }
        c.colour(th.accent);
        if (k == 0) {
            if (f > 0)
                c.box(px + pw / 2 * (1 - (float)f), by, pw / 2 * (float)f, bh, 4 * usc);
            else if (f < 0)
                c.box(px + pw / 2, by, -pw / 2 * (float)f, bh, 4 * usc);
            c.colour(th.dim);
            c.vline(px + pw / 2, by - 2 * usc, bh + 4 * usc);
        } else {
            if (f > 0)
                c.box(px, by, pw * (float)f, bh, 4 * usc);
            c.colour(th.dim);
            c.vline(px + pw * 40 / 46, by - 2 * usc, bh + 4 * usc);  // 0 dB: side as loud as mid
        }
        c.colour(th.dim);
        c.textL(fonts.note, k == 0 ? first : String("mono"), px, by + bh + 9 * usc);
        c.textR(fonts.note, k == 0 ? second : String("wide"), px + pw, by + bh + 9 * usc);
        addHit(hBalance + k, px, py - 10 * usc, pw, 76 * usc);
    }
}

// 5.1 / 7.1 vectorscope: where the sound comes from.
// The speakers on a circle (5.1 after ITU-R BS.775: C ahead, L / R at 30 degrees, Ls / Rs at 110 degrees; 7.1 after
// ITU-R BS.2051 system I: the sides at 90, the rears at 135 degrees), their levels as a shape, and the energy vector as
// a trace with afterglow. In the middle: the sound is spread over all speakers; at the edge: it comes from one speaker.
// 7.1 (2026-12-16, Bernd's wish): the same picture with seven speakers; the angles match the analyzer's (Analyzer.cpp,
// kAngle71), so the trace points at the speaker it should.
void BinocularEditor::drawVectorscope(bn::Canvas& c) {
    const float dx = ux(16), dw = (648 + wx) * usc, dy = uy(dTop), dh = dH * usc;
    const float size = std::floor((dH - 24) * usc);
    const float cx = std::floor(dx + dw / 2), cy = std::floor(dy + dh / 2) + 4 * usc;
    const bool frozen = paused();
    const float scale = 1.0f / c.hair;
    const int S = juce::jmax(8, (int)std::floor(size * scale));
    if (!vecImage.isValid() || vecImage.getWidth() != S || vecBg != th.panel) {
        vecImage = juce::Image(juce::Image::ARGB, S, S, false, juce::SoftwareImageType());
        vecImage.clear(vecImage.getBounds(), Theme::colour(th.panel));
        vecBg = th.panel;
    }
    const double R = S / 2.0 - 22 * usc * scale, h2 = std::floor(S / 2.0);
    // the speakers clockwise around the circle, from L: their angle, the analyzer's channel and the name
    static const float ang51[5] = {-0.5236f, 0.0f, 0.5236f, 1.9199f, -1.9199f};  // L C R Rs Ls
    static const int chan51[5] = {0, 2, 1, 5, 4};
    static const char* names51[5] = {"L", "C", "R", "Rs", "Ls"};
    static const float ang71[7] = {-0.5236f, 0.0f, 0.5236f, 1.5708f, 2.3562f, -2.3562f, -1.5708f};  // L C R Rss Rrs ...
    static const int chan71[7] = {0, 2, 1, 5, 7, 6, 4};
    static const char* names71[7] = {"L", "C", "R", "Rss", "Rrs", "Lrs", "Lss"};
    const bool seven = an.channels == 8;
    const int ns = seven ? 7 : 5;
    const float* ang = seven ? ang71 : ang51;
    const int* chan = seven ? chan71 : chan51;
    const char* const* names = seven ? names71 : names51;
    {
        juce::Graphics ig(vecImage);
        if (!frozen) {
            ig.setColour(Theme::colour(th.panel, (float)(1 - std::pow(0.82, frameDt * 30))));
            ig.fillAll();
        }
        ig.setColour(Theme::colour(th.grid));
        for (float f : {1.0f / 3, 2.0f / 3})
            ig.drawEllipse((float)(h2 - R * f), (float)(h2 - R * f), (float)(2 * R * f), (float)(2 * R * f), 1.0f);
        for (int k = 0; k < ns; k++)
            ig.drawLine((float)h2, (float)h2, (float)(h2 + std::sin(ang[k]) * R), (float)(h2 - std::cos(ang[k]) * R),
                        1.0f);
        ig.setColour(Theme::colour(th.line));
        ig.drawEllipse((float)(h2 - R), (float)(h2 - R), (float)(2 * R), (float)(2 * R), 1.0f);
    }
    // the energy vectors since the last frame, joined by lines (silence breaks the line)
    const int write = an.vecWrite.load(std::memory_order_acquire);
    const int mask = Analyzer::kVecSize - 1;
    const int n = juce::jmin(2048, (write - vecRead + Analyzer::kVecSize) & mask);
    double mx = 0, my = 0;
    int mn = 0;
    if (n > 0 && !frozen) {
        juce::Image::BitmapData bd(vecImage, juce::Image::BitmapData::readWrite);
        const juce::Colour col = Theme::colour(th.mint, 0.8f);
        double lx = 0, ly = 0;
        bool prev = false;
        for (int i = 0; i < n; i++) {
            const int j = (write - n + i + Analyzer::kVecSize) & mask;
            const float vx = an.vecX[(size_t)j], vy = an.vecY[(size_t)j];
            if (std::isnan(vx) || std::isnan(vy)) {
                prev = false;
                continue;
            }
            const double x = h2 + vx * R, y = h2 - vy * R;
            if (prev)
                plotLine(bd, S, S, col, lx, ly, x, y);
            lx = x;
            ly = y;
            prev = true;
            mx += vx;
            my += vy;
            mn++;
        }
    }
    vecRead = write;
    c.g.drawImage(vecImage, juce::Rectangle<float>(cx - (float)h2 / scale, cy - (float)h2 / scale, (float)S / scale,
                                                   (float)S / scale));
    const float r = (float)R / scale;

    // the speaker levels as a shape
    // every speaker follows its energy: up at once, down at 24 dB per second, so the shape moves with the mix
    double db[8];
    for (int k = 0; k < 8; k++) {
        const double now = 10 * std::log10(an.channelPower[(size_t)k] + 1e-20);
        if (!frozen)
            shapeDb[k] = juce::jmax(now, shapeDb[k] - 24 * frameDt);
        db[k] = shapeDb[k];
    }
    // the scale follows the loudest speaker (falls back 3 dB per second): the shape always fills the circle,
    // quiet mixes as well as loud ones; 36 dB under the loudest is the middle
    double loudest = -120;
    for (int k = 0; k < ns; k++)
        loudest = juce::jmax(loudest, db[chan[k]]);
    if (!frozen)
        shapeTop = juce::jmax(loudest, shapeTop - 3 * frameDt);
    juce::Path shape;
    for (int k = 0; k < ns; k++) {
        const float lr = r * (float)juce::jlimit(0.0, 1.0, (db[chan[k]] - shapeTop + 36) / 36);
        const float px = cx + std::sin(ang[k]) * lr, py = cy - std::cos(ang[k]) * lr;
        if (k == 0)
            shape.startNewSubPath(px, py);
        else
            shape.lineTo(px, py);
    }
    shape.closeSubPath();
    c.colour(th.blue, 0.16f);
    c.g.fillPath(shape);
    c.colour(th.blue, 0.9f);
    c.g.strokePath(shape, juce::PathStrokeType(1.4f * usc, juce::PathStrokeType::curved));
    // where the sound sits now: the mean of this frame's vectors
    if (mn > 0 && !frozen) {
        lastVecX = mx / mn;
        lastVecY = my / mn;
    }
    if (!std::isnan(lastVecX)) {
        c.colour(th.text);
        c.disc(cx + (float)lastVecX * r, cy - (float)lastVecY * r, 3.5f * usc);
    }
    // the speakers, their names and levels
    for (int k = 0; k < ns; k++) {
        const float sx = cx + std::sin(ang[k]) * r, sy = cy - std::cos(ang[k]) * r;
        c.colour(th.panel);
        c.disc(sx, sy, 4 * usc);
        c.colour(db[chan[k]] > -60 ? th.blue : th.dim);
        c.ring(sx, sy, 4 * usc, 1.4f * usc);
        const float lx = cx + std::sin(ang[k]) * (r + 16 * usc), ly = cy - std::cos(ang[k]) * (r + 14 * usc);
        c.colour(th.muted);
        c.textC(fonts.label, names[k], lx, ly);
    }
    c.colour(th.dim);
    c.textR(fonts.note, "LFE " + (db[3] > -100 ? oneDecimal(db[3]) + " dB" : String("--")), dx + dw - 14 * usc,
            dy + dh - 14 * usc);
    addHit(hVector, cx - size / 2, dy, size, dh);

    // side panels: left / right and front / rear, each a value and a bar
    const float pw = 150 * usc;
    // (7.1: the rears count to their side and to the rear; in 5.1 channels 6 and 7 stay 0)
    const auto& P = an.channelPower;
    const double left = P[0] + P[4] + P[6], right = P[1] + P[5] + P[7];
    const double front = P[0] + P[1] + P[2], rear = P[4] + P[5] + P[6] + P[7];
    for (int k = 0; k < 2; k++) {
        const float px = k == 0 ? dx + 26 * usc : dx + dw - 26 * usc - pw;
        const float py = cy - 34 * usc;
        const double a = k == 0 ? left : front, b = k == 0 ? right : rear;
        const bool has = a + b > 1e-10;
        const double d = has ? 10 * std::log10((a + 1e-20) / (b + 1e-20)) : 0;
        c.colour(th.muted);
        c.textC(fonts.label, k == 0 ? "Left / right" : "Front / rear", px + pw / 2, py);
        String v = !has                  ? String("--")
                   : std::fabs(d) < 0.25 ? String(k == 0 ? "Centered" : "Even")
                   : std::fabs(d) > 60
                       ? String(k == 0 ? (d > 0 ? "Left only" : "Right only") : (d > 0 ? "Front only" : "Rear only"))
                       : String(k == 0 ? (d > 0 ? "L " : "R ") : (d > 0 ? "Front " : "Rear ")) +
                             oneDecimal(std::fabs(d)) + " dB";
        c.colour(th.text);
        c.textC(fonts.value, v, px + pw / 2, py + 20 * usc);
        const float by = py + 38 * usc, bh = 8 * usc;
        c.colour(th.panel2);
        c.box(px, by, pw, bh, 4 * usc);
        if (!th.dark) {
            c.colour(th.line);
            c.frame(px, by, pw, bh, 4 * usc);
        }
        const float f = (float)juce::jlimit(-1.0, 1.0, d / 12);
        c.colour(th.accent);
        if (f > 0)
            c.box(px + pw / 2 * (1 - f), by, pw / 2 * f, bh, 4 * usc);
        else if (f < 0)
            c.box(px + pw / 2, by, -pw / 2 * f, bh, 4 * usc);
        c.colour(th.dim);
        c.vline(px + pw / 2, by - 2 * usc, bh + 4 * usc);
        c.textL(fonts.note, k == 0 ? "L" : "front", px, by + bh + 9 * usc);
        c.textR(fonts.note, k == 0 ? "R" : "rear", px + pw, by + bh + 9 * usc);
        addHit(k == 0 ? hBalance : hFrontRear, px, py - 10 * usc, pw, 76 * usc);
    }
}

// The loudness verdict against the target, every frame and on every page: the strip shows it next to the integrated
// value, the loudness page colors its readings with it, and the status line explains it on hover.
// 2026-12-16: moved out of drawLoudness, because the readings strip (on every page) needs it too.
void BinocularEditor::computeVerdicts() {
    const int p = (int)std::floor(proc.get(bn::pTarget) + 0.5);
    const int measure = (int)std::floor(proc.get(bn::pMeasure) + 0.5);
    const Target& tg = bn::targetAt(p);
    const double target = tg.lufs, tol = tg.tol;
    const int peakLimit = tg.peak;
    const bool live = an.measuring && !paused();
    const double tp = an.truePeakMax > 0 ? 20 * std::log10(an.truePeakMax) : -200;
    const double wide = tg.film ? 20 : 15;
    // dialog-gated targets (Netflix, Prime Video, ATSC long-form) judge the dialog once enough of it is found
    useDialogNow = tg.dialog && an.dialog > -70 && an.dialogShare >= 0.1;
    const bool useDialog = useDialogNow;
    const double judged = useDialog ? an.dialog : an.integrated;
    {
        const String name = tg.name;
        String head, detail;
        juce::uint32 col;
        if (judged <= -70) {
            col = th.dim;
            head = "Waiting for audio";
            detail = live ? "measuring ..." : measure >= 1 ? "starts when the DAW plays" : "no signal yet";
        } else if (tg.leqMax != 0) {
            // cinema (2026-12-18): judged on Leq(m) in the spec check, so the LUFS value is only shown
            col = th.dim;
            head = "Not judged";
            detail = "cinema is judged in Leq(m) (" + (an.leqm > -100 ? oneDecimal(an.leqm) + " dB" : String("--")) +
                     "), see the spec check";
        } else {
            const double dev = judged - target;
            const String tolText = String::fromUTF8(" \xc2\xb1") + (tol < 1 ? "0.5" : tol < 1.5 ? "1" : "2");
            if (tg.dialog) {
                const String lu = oneDecimal(std::fabs(dev)) + " LU";
                if (std::fabs(dev) <= tol) {
                    col = th.mint;
                    head = "On target";
                    detail = useDialog ? "dialog " + String(dev >= 0 ? "+" : "-") + lu + " from " +
                                             String((int)target) + tolText
                                       : "full mix " + String(dev >= 0 ? "+" : "-") + lu + ", little dialog";
                } else {
                    col = th.red;
                    head = dev > 0 ? "Too loud" : "Too quiet";
                    detail = useDialog ? "dialog " + lu + (dev > 0 ? " over " : " under ") + String((int)target) +
                                             (dev > 0 ? ", turn down" : ", turn up")
                                       : "full mix " + lu + (dev > 0 ? " over" : " under") + ", little dialog";
                }
            } else if (std::fabs(dev) <= tol) {
                col = th.mint;
                head = "On target";
                detail = String(dev >= 0 ? "+" : "") + oneDecimal(dev) + " LU from " + name + " (" +
                         String((int)target) + tolText + ")";
            } else if (tg.streaming) {
                if (dev > 0) {
                    col = th.warn;
                    head = "Turned down";
                    detail = name + " plays it " + oneDecimal(dev) + " dB quieter";
                } else {
                    col = th.blue;
                    head = "Below target";
                    detail = oneDecimal(-dev) + " LU under " + String((int)target) + ", may sound quiet";
                }
            } else {
                col = th.red;
                if (dev > 0) {
                    head = "Too loud";
                    detail =
                        oneDecimal(dev) + " LU over " + String((int)target) + ", turn down " + oneDecimal(dev) + " dB";
                } else {
                    head = "Too quiet";
                    detail =
                        oneDecimal(-dev) + " LU under " + String((int)target) + ", turn up " + oneDecimal(-dev) + " dB";
                }
            }
        }
        verdictColour[0] = col;
        verdictText[0] = head + ": " + detail + ".";
        if (an.truePeakMax <= 0.000001) {
            verdictColour[1] = th.dim;
            verdictText[1] = "True peak: no signal yet.";
        } else if (tp > peakLimit) {
            verdictColour[1] = th.red;
            verdictText[1] =
                "True peak too high: " + oneDecimal(tp) + " dBTP, " + name + " allows " + String(peakLimit) + ".";
        } else {
            verdictColour[1] = th.mint;
            verdictText[1] = "True peak OK: " + oneDecimal(tp) + " dBTP, limit " + String(peakLimit) + ".";
        }
        if (an.range < 0) {
            verdictColour[2] = th.dim;
            verdictText[2] = "Loudness range: needs a few seconds.";
        } else if (an.range > wide) {
            verdictColour[2] = th.warn;
            verdictText[2] = "Wide loudness range: " + oneDecimal(an.range) + " LU, quiet parts may get lost.";
        } else {
            verdictColour[2] = th.mint;
            verdictText[2] = "Loudness range: " + oneDecimal(an.range) + " LU, " +
                             (an.range < 4   ? "very even."
                              : an.range < 8 ? "even."
                              : tg.film      ? "fine for film."
                                             : "natural dynamics.");
        }
    }

    // the short form for the strip: the verdict and how far from the target
    verdictHead = verdictText[0].upToFirstOccurrenceOf(":", false, false);
    if (judged <= -70)
        verdictShort = verdictText[0].fromFirstOccurrenceOf(": ", false, false).upToLastOccurrenceOf(".", false, false);
    else {
        const double dev = judged - target;
        verdictShort = (useDialog ? "dialog " : "") + String(dev >= 0 ? "+" : "") + oneDecimal(dev) + " LU";
    }
}

// The loudness page, top to bottom (momentary, short-term and integrated are in the readings strip above it):
//   1. a slim bar: history span, target, measure mode, reset; on the right what to show (graph, meters, 5.1 order)
//      and the chevron that folds the bar away (then the numbers move up and the graph gets its room)
//   2. the three numbers that complete a delivery check (true peak, loudness range, dialog), each with its verdict
//   3. the history graph (time runs left to right, now at the right edge) and the meters; each can be hidden
//   4. one line for the rest: the maxima, timecode, measured time
// 2026-12-16 (Bernd's wish "key values always visible"): integrated, momentary and short-term moved from this page
// into the strip, which is on every page; here they would only be shown twice.
void BinocularEditor::drawLoudness(bn::Canvas& c) {
    const int p = (int)std::floor(proc.get(bn::pTarget) + 0.5);
    const int span = (int)std::floor(proc.get(bn::pSpan) + 0.5);
    const int measure = (int)std::floor(proc.get(bn::pMeasure) + 0.5);
    const Target& tg = bn::targetAt(p);
    const double target = tg.lufs, tol = tg.tol;
    const int peakLimit = tg.peak;
    // cinema (2026-12-18): Leq(m) decides, so the graph shows no LUFS target line or band and colours every moment
    // mint (colour tolerance 99 LU). Showing -23 as a target would suggest a LUFS spec that does not exist for cinema.
    const bool cinema = tg.leqMax != 0;
    const double colourTol = cinema ? 99.0 : tol;
    static const double zoomLu[5] = {12, 18, 24, 32, 48}, zoomGrid[5] = {2, 3, 5, 10, 10};
    const int zoom = juce::jlimit(0, 4, (int)std::floor(proc.get(bn::pLoudZoom) + 0.5));
    const double R = zoomLu[zoom], gridStep = zoomGrid[zoom];
    const double lo = target - R * 26 / 32, hi = target + R * 6 / 32;  // the target at 80 % of the height
    const bool live = an.measuring && !paused();
    const bool showGraph = proc.get(bn::pShowGraph) >= 0.5, showMeters = proc.get(bn::pShowMeters) >= 0.5;
    const bool showSpec = proc.get(bn::pShowSpec) >= 0.5, wholeMix = proc.get(bn::pWholeMix) >= 0.5;
    const float wp = wx * usc;
    const float left = ux(26), right = ux(654) + wp;

    // ---- top bar (folded away: only the chevron stays, at the same place)
    const float tby = uy(dTop + 10), tbh = 18 * usc;
    const bool bar = controlsShown();
    controlsToggle(c, right - 8 * usc, tby + tbh / 2);
    const int nch = an.channels;
    const bool filmOrder = nch >= 6 && proc.get(bn::pMeterOrder) >= 0.5;
    float tx = left;
    if (bar) {
        // the span box is 16 units wider than before 2026-12-16, so "Whole mix" fits next to its arrow
        spanBox = {tx, tby, 70 * usc, tbh};
        addHit(hSpan, tx, tby, spanBox.getWidth(), tbh);
        dropdown(c, tx, tby, spanBox.getWidth(), tbh, hover == hSpan || listOpen == 1,
                 wholeMix ? String("Whole mix") : String(kSpanNames[span]), fonts.note);
        tx += 76 * usc;
        targetBox = {tx, tby, 128 * usc, tbh};
        addHit(hTarget, tx, tby, targetBox.getWidth(), tbh);
        dropdown(c, tx, tby, targetBox.getWidth(), tbh, hover == hTarget || listOpen == 3, tg.name, fonts.note);
        tx += 134 * usc;
        measureBox = {tx, tby, 70 * usc, tbh};
        addHit(hMeasure, tx, tby, measureBox.getWidth(), tbh);
        dropdown(c, tx, tby, measureBox.getWidth(), tbh, hover == hMeasure || listOpen == 2, kMeasureNames[measure],
                 fonts.note);
        tx += 76 * usc;
        addHit(hLoudReset, tx, tby, 46 * usc, tbh);
        button(c, tx, tby, 46 * usc, tbh, false, hover == hLoudReset, "Reset");
        // the loudness report (2026-12-16): next to Reset, because both act on the measurement as a whole
        tx += 52 * usc;
        addHit(hReport, tx, tby, 52 * usc, tbh);
        button(c, tx, tby, 52 * usc, tbh, false, hover == hReport, "Report");
        // right: what to show, and in 5.1 / 7.1 the meter order (left of the chevron)
        float rx = right - 22 * usc;
        rx -= 52 * usc;
        addHit(hShowMeters, rx, tby, 52 * usc, tbh);
        button(c, rx, tby, 52 * usc, tbh, showMeters, hover == hShowMeters, "Meters");
        rx -= 54 * usc;
        addHit(hShowGraph, rx, tby, 50 * usc, tbh);
        button(c, rx, tby, 50 * usc, tbh, showGraph, hover == hShowGraph, "Graph");
        // the spec check (2026-12-16): a switch like Graph and Meters, so each part of the page can be hidden alike
        rx -= 54 * usc;
        addHit(hShowSpec, rx, tby, 50 * usc, tbh);
        button(c, rx, tby, 50 * usc, tbh, showSpec, hover == hShowSpec, "Spec");
        if (nch >= 6 && showMeters) {
            rx -= 58 * usc;
            orderBox = {rx, tby, 54 * usc, tbh};
            addHit(hMeterOrder, rx, tby, 54 * usc, tbh);
            dropdown(c, rx, tby, 54 * usc, tbh, hover == hMeterOrder || listOpen == 6, filmOrder ? "Film" : "ITU",
                     fonts.note);
        }
    }

    // ---- the verdict (computeVerdicts, every frame): colors on the readings and text on hover
    const double tp = an.truePeakMax > 0 ? 20 * std::log10(an.truePeakMax) : -200;
    const double wide = tg.film ? 20 : 15;
    const bool useDialog = useDialogNow;

    // ---- the three numbers that complete a delivery check, each with its verdict in one short line
    // (2026-12-16: integrated moved to the strip; the three left get its large figures, a third of the width each)
    const float statsY = dTop + (bar ? 36 : 10);  // units; folded bar: the numbers move up into its place
    {
        const float sy = uy(statsY), colW = (right - left) / 3;
        const double dev = (useDialog ? an.dialog : an.integrated) - target;
        const String devText = String(dev >= 0 ? "+" : "") + oneDecimal(dev) + " LU";

        struct Stat {
            const char* label;
            double v;
            bool has;
            const char* unit;
            juce::uint32 dot;
            String note;
            int id;
        };

        String n3;
        if (an.measuredSlots <= 0 || an.dialog <= -70)
            n3 = an.measuredSlots > 0 ? "no dialog found yet" : "--";
        else if (tg.dialog && useDialog)
            n3 = verdictText[0].upToFirstOccurrenceOf(":", false, false) + ", " + devText;
        else
            n3 = String((int)std::floor(an.dialogShare * 100 + 0.5)) + " % of the time";
        const bool tpHas = an.truePeakMax > 0;
        const Stat st[3] = {
            {"TRUE PEAK MAX", tp, tpHas, "dBTP", verdictColour[1],
             !tpHas           ? String("no signal yet")
             : tp > peakLimit ? "too high, limit " + String(peakLimit)
                              : "OK, limit " + String(peakLimit),
             hReading0 + 5},
            {"LOUDNESS RANGE", an.range, an.range >= 0, "LU", verdictColour[2],
             an.range < 0      ? String("needs a few seconds")
             : an.range > wide ? String("wide, quiet parts may get lost")
                               : String(an.range < 4   ? "very even"
                                        : an.range < 8 ? "even"
                                        : tg.film      ? "fine for film"
                                                       : "natural dynamics"),
             hReading0 + 4},
            {"DIALOG", an.dialog, an.dialog > -70, "LUFS",
             an.dialog <= -70           ? th.dim
             : (tg.dialog && useDialog) ? verdictColour[0]
                                        : th.muted,
             n3, hReading0 + 3},
        };
        for (int k = 0; k < 3; k++) {
            const auto& t = st[k];
            const float cx = left + k * colW, px = cx + (k ? 14 * usc : 0);
            if (k) {
                c.colour(th.line);
                c.vline(cx, sy + 2 * usc, 54 * usc);
            }
            addHit(t.id, cx, sy, colW, 58 * usc);
            c.colour(th.dim);
            c.textL(fonts.caps, t.label, px, sy + 5 * usc);
            const juce::Font& vf = fonts.valueHuge;
            const String vs = t.has ? oneDecimal(t.v) : String("--");
            const float vy = sy + 26 * usc;
            c.colour(t.has ? th.text : th.dim);
            c.textL(vf, vs, px - 1 * usc, vy);
            c.colour(th.dim);
            c.textL(fonts.tiny, t.unit, px + bn::Canvas::width(vf, vs) + 4 * usc, vy + 5 * usc);
            c.colour(t.dot);
            c.disc(px + 3 * usc, sy + 50 * usc, 2.6f * usc);
            c.colour(th.muted);
            c.textL(fonts.tiny, t.note, px + 10 * usc, sy + 50 * usc);
        }
        c.colour(th.line);
        c.hline(left, uy(statsY + 64), right - left);
    }

    // ---- the content area: graph and meters
    const float cy0 = uy(statsY + 80), cy1 = uy(428 + ex);  // the bar area; time labels and the info line below
    const float gh = cy1 - cy0;
    // the spec check takes a column on the left (2026-12-16); graph and meters share what is left. A spec overlay on
    // the graph was rejected: it would hide the newest loudness, which is what one watches while mixing.
    const float specW = 196 * usc;
    if (showSpec)
        drawSpec(c, left, cy0 - 8 * usc, specW, cy1 + 10 * usc - (cy0 - 8 * usc), tg);
    const float cl = showSpec ? left + specW + 22 * usc : left;  // where graph and meters begin
    // the meters: LUFS (M, S) on the graph's scale, then the peaks (true peak, dBFS) on their own
    const float unit = showGraph ? 1.0f : 1.0f;
    float mScale = 1.0f;
    // 7.1 (2026-12-16): eight meters, a little wider apart than 5.1's so the three-letter names (Lss, Lrs) fit
    const float peakStep = nch == 8 ? 15 : nch == 6 ? 12 : 14, peakW = nch >= 6 ? 7 : 9;
    // the loudness bars: M always, S and I as chosen (2026-12-18, Bernd's wish "integrated also as a vertical bar,
    // on by default; short-term optional"). Integrated as a bar shows at a glance how far the whole mix sits from
    // the target line while M and S move around it. Rejected: an integrated line across the M and S bars (it hides
    // under their tops exactly when they are on target, the moment one wants to compare).
    const bool barS = proc.get(bn::pMeterS) >= 0.5, barI = proc.get(bn::pMeterI) >= 0.5;
    const int nLu = 1 + (barS ? 1 : 0) + (barI ? 1 : 0);
    // the integrated bar is 24 units wide, M and S 12 (2026-12-19, Bernd: "integrated a bit wider than momentary and
    // short-term", first 18, then "make it even wider"): the wider bar reads as the result of the whole measurement
    // and stands apart from the two live bars without a label. Rejected: a different shape or a frame (more visual
    // noise in a calm view).
    const float iW = 24.0f;
    const float luW = (nLu - (barI ? 1 : 0)) * 12.0f + (barI ? iW : 0.0f) + (nLu - 1) * 16.0f;  // units: bars, gaps
    const float blockW = luW + 18 + (nch - 1) * peakStep + peakW + 26;  // units: loudness bars, gap, peaks, scale
    float mx0;
    if (showMeters && showGraph)
        mx0 = right - blockW * usc;
    else if (showMeters) {  // no graph: the meters get the whole width, with a LUFS scale of their own
        mScale = juce::jmin(2.2f, (right - cl - 40 * usc) / (blockW * usc));
        mx0 = cl + 40 * usc + ((right - cl - 40 * usc) - blockW * usc * mScale) / 2;
    } else
        mx0 = right;
    juce::ignoreUnused(unit);
    const float gx0 = cl + 34 * usc, gx1 = showMeters && showGraph ? mx0 - 18 * usc : right, gw = gx1 - gx0;
    auto map = [&](double L) {
        return cy1 - gh * (float)juce::jlimit(0.0, 1.0, (L - lo) / (hi - lo));
    };
    const float scaleX = showGraph ? gx0 : mx0 - 8 * usc;  // where the LUFS numbers sit (right-aligned)

    if (showGraph || showMeters) {
        // the LUFS scale (grid only across the graph)
        for (double v = std::ceil((lo + 0.01) / gridStep) * gridStep; v < hi - 0.05; v += gridStep) {
            if (showGraph) {
                c.colour(th.grid);
                c.hline(gx0, map(v), gw);
            }
            if (std::fabs(v - target) > gridStep * 0.25) {
                c.colour(th.dim);
                c.textR(fonts.axis, String((int)v), scaleX - 6 * usc, map(v));
            }
        }
        c.colour(cinema ? th.dim : th.mint);
        c.textR(fonts.axis, String((int)target), scaleX - 6 * usc, map(target));
        addHit(hLoudScale, scaleX - 34 * usc, cy0, 34 * usc, gh);
    }
    if (showGraph) {
        const float gy0 = cy0, gy1 = cy1;
        if (!cinema) {
            c.colour(Theme::mix(th.panel, th.mint, th.dark ? 0.10 : 0.12));
            c.rect(gx0, map(target + tol), gw, juce::jmax(c.hair, map(target - tol) - map(target + tol)));
        }
        for (int k = 1; k < 4; k++) {
            c.colour(th.grid);
            c.vline(gx0 + gw * k / 4, gy0, gh);
        }
        if (!cinema) {
            c.colour(th.mint);
            c.rect(gx0, map(target) - 0.7f * usc, gw, juce::jmax(c.hair, 1.4f * usc));
        }
        c.colour(th.line);
        c.hline(gx0, gy1, gw);
        if (wholeMix)
            drawWholeMix(c, gx0, gy0, gw, gh, lo, hi, tg);  // the whole mix with its outliers (2026-12-16)
    }
    // the span view: the history of the chosen span (a block of its own since 2026-12-16, so the whole-mix view could
    // be added without moving this code)
    if (showGraph && !wholeMix) {
        const float gy0 = cy0, gy1 = cy1;
        // the history: 360 steps, the oldest on the left. Filled softly, with a clean line on top in the color of each
        // moment (mint on target, amber and red louder, blue quieter). The line runs straight from step to step.
        const int newest = an.newestStep;
        const int N = Analyzer::kSteps;
        for (int k = 0; k < N; k++) {
            const int s = (newest + 1 + k) % N;
            const double e = an.stepEnergy[(size_t)s], cnt = an.stepCount[(size_t)s];
            stepY[(size_t)k] = (newest >= 0 && cnt > 0 && e > 0) ? map(-0.691 + 10 * std::log10(e / cnt)) : -1.0f;
        }
        const float cw = gw / N;
        for (int k = 0; k < N; k++) {
            const float y = stepY[(size_t)k];
            if (y < 0)
                continue;
            const int s = (newest + 1 + k) % N;
            const float yl = (k > 0 && stepY[(size_t)k - 1] >= 0) ? (y + stepY[(size_t)k - 1]) / 2 : y;
            const float yn = (k < N - 1 && stepY[(size_t)k + 1] >= 0) ? stepY[(size_t)k + 1] : y;
            const float yr = (y + yn) / 2;
            const juce::uint32 col = th.loudness(
                -0.691 + 10 * std::log10(an.stepEnergy[(size_t)s] / an.stepCount[(size_t)s]), target, colourTol);
            const float x0 = gx0 + k * cw, xm = x0 + cw / 2, x1 = x0 + cw;
            const float x2 =
                k < N - 1 ? x1 + juce::jmax(c.hair, 0.3f * cw) : x1;  // a pixel over the next step: no seams
            const float ye = yr + (yn - yr) * juce::jmin(1.0f, (x2 - x1) / juce::jmax(0.0001f, 0.5f * cw));
            c.colour(Theme::mix(th.panel, col, th.dark ? 0.32 : 0.30));
            c.polygon({x0, gy1, x0, yl, xm, y, x1, yr, x2, ye, x2, gy1});
            c.colour(col);
            c.line(x0, yl, xm, y, 1.6f * usc);
            c.line(xm, y, x1, yr, 1.6f * usc);
        }
        if (an.integrated > -70 && an.integrated > lo && an.integrated < hi) {
            c.colour(th.text, 0.55f);
            c.hline(gx0, map(an.integrated), gw);
        }
        c.colour(th.dim);
        c.textL(fonts.axis, String("-") + kSpanNames[span], gx0, gy1 + 10 * usc);
        c.textR(fonts.axis, "now", gx1, gy1 + 10 * usc);
        addHit(hHistory, gx0, gy0, gw, gh);
        // crosshair: the mouse over the graph shows the time and the loudness of that step
        if (hover == hHistory && listOpen == 0) {
            const int k = juce::jlimit(0, N - 1, (int)std::floor((mousePos.x - gx0) / cw));
            const float xm = gx0 + (k + 0.5f) * cw;
            c.colour(th.text, 0.35f);
            c.vline(xm, gy0, gh);
            const int st = (newest + 1 + k) % N;
            const double e = an.stepEnergy[(size_t)st], cnt = an.stepCount[(size_t)st];
            const double secsAgo = (N - 1 - k) * (bn::HistoryGraph::spanSlots(span) / (double)N) * 0.1;
            const int sa = (int)std::floor(secsAgo + 0.5);
            const String when = sa == 0      ? String("now")
                                : sa >= 3600 ? String::formatted("-%d:%02d:%02d", sa / 3600, sa / 60 % 60, sa % 60)
                                             : String::formatted("-%d:%02d", sa / 60, sa % 60);
            const bool has = newest >= 0 && cnt > 0 && e > 0;
            const double L = has ? -0.691 + 10 * std::log10(e / cnt) : -200;
            const String val = has ? oneDecimal(L) + " LUFS" : String("--");
            if (has && L > lo && L < hi) {
                c.colour(th.loudness(L, target, colourTol));
                c.disc(xm, map(L), 3 * usc);
            }
            const float bw = juce::jmax(bn::Canvas::width(fonts.valueTiny, val), bn::Canvas::width(fonts.tiny, when)) +
                             14 * usc,
                        bh = 30 * usc;
            float bx = xm + 8 * usc;
            if (bx + bw > gx1)
                bx = xm - 8 * usc - bw;
            const float by = gy0 + 6 * usc;
            c.colour(th.panel2);
            c.box(bx, by, bw, bh, 6 * usc);
            c.colour(th.line);
            c.frame(bx, by, bw, bh, 6 * usc);
            c.colour(th.muted);
            c.textL(fonts.tiny, when, bx + 7 * usc, by + 9 * usc);
            c.colour(has ? th.text : th.dim);
            c.textL(fonts.valueTiny, val, bx + 7 * usc, by + 21 * usc);
        }
    }
    if (showMeters) {
        const float k = mScale;
        const float headY = cy0 - 8 * usc;
        // I (if shown) on the left, then M, then S if shown. 2026-12-19 (Bernd: "put the integrated bar on the left"):
        // the result comes first, next to the graph's newest loudness; the live bars follow toward the peaks.
        // Before: M, S, I from left to right.
        c.colour(th.dim);
        c.textC(fonts.caps, "LUFS", mx0 + luW / 2 * usc * k, headY);
        int kinds[3] = {0, 0, 0}, nb = 0;  // 0 momentary, 1 short-term, 2 integrated
        if (barI)
            kinds[nb++] = 2;
        kinds[nb++] = 0;
        if (barS)
            kinds[nb++] = 1;
        float xu = 0;  // units from mx0 to the current bar
        for (int b = 0; b < nb; b++) {
            const int m = kinds[b];
            const float x = mx0 + xu * usc * k;
            const float mw = (m == 2 ? iW : 12.0f) * usc * k;
            xu += (m == 2 ? iW : 12.0f) + 16.0f;
            const double v = m == 0 ? an.momentary : m == 1 ? an.shortTerm : an.integrated;
            c.colour(th.panel2);
            c.box(x, cy0, mw, gh, 3 * usc);
            if (!th.dark) {
                c.colour(th.line);
                c.frame(x, cy0, mw, gh, 3 * usc);
            }
            if (v > lo) {
                const float my = map(v);
                // integrated takes the verdict's color (dialog-gated targets judge the dialog, so it is neutral then)
                // and stays at full strength when the DAW stops: it is the result of the measurement, not a live value.
                // Momentary violet, short-term blue (2026-12-19, Bernd's wish, see Theme::barM). The neutral integrated
                // bar was blue until then; it is gray now so it does not look like the short-term bar.
                if (m == 2)
                    c.colour(cinema || useDialog ? th.muted : verdictColour[0]);
                else
                    c.colour(m == 0 ? th.barM : th.barS, live ? 1.0f : 0.5f);
                c.box(x, my, mw, cy1 - my, 3 * usc);
            }
            if (!cinema) {  // no LUFS target for cinema (2026-12-18)
                c.colour(th.mint);
                c.rect(x - 1 * usc, map(target) - 0.7f * usc, mw + 2 * usc, juce::jmax(c.hair, 1.4f * usc));
            }
            c.colour(th.dim);
            c.textC(fonts.meter, m == 0 ? "M" : m == 1 ? "S" : "I", x + mw / 2, cy1 + 10 * usc);
            addHit(m == 2 ? (int)hBarI : hReading0 + m, x - 3 * usc, cy0, mw + 6 * usc, gh);
        }
        // peaks: what came since the last frame, falling back 20 dB per second, the highest held for 2 s
        const float px0 = mx0 + (luW + 18) * usc * k;
        const float pw = peakW * usc * k, pstep = peakStep * usc * k;
        const float pspan = (nch - 1) * pstep + pw;
        c.colour(th.dim);
        c.textC(fonts.caps, nch >= 6 ? "PEAK dBTP" : "PEAK", px0 + pspan / 2, headY);
        const bool frozen = paused();
        // the analyzer's channels: L R C LFE Ls Rs, in 7.1 L R C LFE Lss Rss Lrs Rrs; the order on screen:
        //   ITU   L R C LFE Ls Rs            7.1: L R C LFE Lss Rss Lrs Rrs
        //   Film  L C R Ls Rs LFE            7.1: L C R Lss Rss Lrs Rrs LFE (Pro Tools' film order)
        static const char* chNames51[6] = {"L", "R", "C", "LF", "Ls", "Rs"};
        static const char* chNames71[8] = {"L", "R", "C", "LF", "Lss", "Rss", "Lrs", "Rrs"};
        static const int itu[8] = {0, 1, 2, 3, 4, 5, 6, 7}, film51[6] = {0, 2, 1, 4, 5, 3},
                         film71[8] = {0, 2, 1, 4, 5, 6, 7, 3};
        const char* const* chNames = nch == 8 ? chNames71 : chNames51;
        const int* film = nch == 8 ? film71 : film51;
        for (int slot = 0; slot < nch; slot++) {
            const int ch = filmOrder ? film[slot] : itu[slot];
            const float v = an.peaks[(size_t)ch].exchange(0.0f);
            const double d = v > 0.000001f ? 20 * std::log10((double)v) : -120;
            if (!frozen) {
                peakDb[ch] = juce::jmax(d, peakDb[ch] - 20 * frameDt);
                if (d >= holdDb[ch]) {
                    holdDb[ch] = d;
                    holdTime[ch] = 0;
                } else {
                    holdTime[ch] += frameDt;
                    if (holdTime[ch] > 2)
                        holdDb[ch] = juce::jmax(peakDb[ch], holdDb[ch] - 20 * frameDt);
                }
            }
            const float x = px0 + slot * pstep;
            c.colour(th.panel2);
            c.box(x, cy0, pw, gh, 3 * usc);
            if (!th.dark) {
                c.colour(th.line);
                c.frame(x, cy0, pw, gh, 3 * usc);
            }
            if (peakDb[ch] > -60) {
                const float my = cy1 - gh * (float)juce::jmin(1.0, (peakDb[ch] + 60) / 60);
                c.colour(peakDb[ch] > peakLimit ? th.red : peakDb[ch] > peakLimit - 6 ? th.warn : th.mint);
                c.box(x, my, pw, cy1 - my, 3 * usc);
            }
            if (holdDb[ch] > -60) {
                c.colour(holdDb[ch] > peakLimit ? th.red : th.text, 0.9f);
                c.rect(x, cy1 - gh * (float)juce::jmin(1.0, (holdDb[ch] + 60) / 60), pw,
                       juce::jmax(c.hair, 1.5f * usc));
            }
            c.colour(th.dim);
            c.textC(fonts.meter, chNames[ch], x + pw / 2, cy1 + 10 * usc);
            addHit(hPeaks, x - 1 * usc, cy0, pw + 2 * usc, gh);
        }
        c.colour(th.dim);
        for (int v : {0, -6, -12, -24, -36, -48})
            c.textL(fonts.meter, String(v), px0 + pspan + 6 * usc, cy1 - gh * (v + 60) / 60.0f);
    }
    if (!showGraph && !showMeters) {
        c.colour(th.dim);
        c.textC(fonts.note,
                showSpec ? "Graph and meters are hidden."
                         : "Graph and meters are hidden. Switch them on in the bar above.",
                (cl + right) / 2, (cy0 + cy1) / 2);
    }

    // ---- one line for the rest: live values and maxima on the left, timecode and measured time on the right
    {
        const float ly = uy(457 + ex);
        float x = left;
        auto item = [&](int id, const String& label, const String& value, juce::uint32 vcol) {
            const float w0 = bn::Canvas::width(fonts.tiny, label + " "), w1 = bn::Canvas::width(fonts.valueTiny, value);
            addHit(id, x, ly - 7 * usc, w0 + w1, 14 * usc);
            c.colour(th.muted);
            c.textL(fonts.tiny, label, x, ly);
            c.colour(vcol);
            c.textL(fonts.valueTiny, value, x + w0, ly);
            x += w0 + w1 + 14 * usc;
        };
        const auto lv = [](double v) {
            return v > -70 ? oneDecimal(v) : String("--");
        };
        // (momentary and short-term themselves are in the readings strip since 2026-12-16)
        item(hMaxMomentary, "Max M", lv(an.momentaryMax), th.text);
        item(hMaxShort, "Max S", lv(an.shortTermMax), th.text);
        c.colour(th.dim);
        c.textL(fonts.tiny, "LUFS", x - 10 * usc, ly);
        // right
        double secs = 0;
        if (auto* ph = proc.getPlayHead())
            if (auto p2 = ph->getPosition())
                if (auto t = p2->getTimeInSeconds())
                    secs = *t;
        const int fps = juce::jlimit(0, 5, (int)std::floor(proc.get(bn::pFps) + 0.5));
        const int sec = an.measuredSlots / 10;
        const String meas = (sec >= 3600 ? String::formatted("%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60)
                                         : String::formatted("%d:%02d", sec / 60, sec % 60)) +
                            " measured";
        const float wm = bn::Canvas::width(fonts.tiny, meas);
        addHit(hReading0 + 6, right - wm, ly - 7 * usc, wm, 14 * usc);
        c.colour(th.muted);
        c.textR(fonts.tiny, meas, right, ly);
        const String tc = timecode(secs, fps, juce::jlimit(0, 2, (int)std::floor(proc.get(bn::pTcStart) + 0.5)));
        const String tl = String("TC ") + kFpsNames[fps] + " ";
        const float wt = bn::Canvas::width(fonts.valueTiny, tc), wl = bn::Canvas::width(fonts.tiny, tl);
        const float tx1 = right - wm - 16 * usc;
        tcBox = {tx1 - wt - wl, ly - 7 * usc, wt + wl, 14 * usc};
        addHit(hTimecode, tcBox.getX(), tcBox.getY(), tcBox.getWidth(), tcBox.getHeight());
        c.colour(hover == hTimecode || listOpen == 4 ? th.text : th.muted);
        c.textL(fonts.tiny, tl, tcBox.getX(), ly);
        c.colour(th.blue);
        c.textR(fonts.valueTiny, tc, tx1, ly);
    }
}

// =====================================================================================================================
//  Below the display
// =====================================================================================================================

// The total: the full signal's correlation on one classic bar from -1 to +1, with its held low.
void BinocularEditor::drawTotal(bn::Canvas& c) {
    const float y = uy(totalY), h = 10 * usc, x = ux(54), w = (562 + wx) * usc;
    c.colour(th.muted);
    c.textL(fonts.label, "Total", ux(16), y + h / 2);
    c.colour(th.panel2);
    c.box(x, y, w, h, 5 * usc);
    if (!th.dark) {
        c.colour(th.line);
        c.frame(x, y, w, h, 5 * usc);
    }
    const float mid = std::floor(x + w / 2);
    if (an.totalValid) {
        const double v = an.total;
        const float xv = std::floor(x + w * (float)(v + 1) / 2);
        c.colour(th.correlation(v));
        if (v >= 0)
            c.box(mid, y, juce::jmax(h, xv - mid + h / 2), h, 5 * usc);
        else
            c.box(juce::jmin(xv - h / 2, mid - h), y, juce::jmax(h, mid - xv + h / 2), h, 5 * usc);
        if (proc.get(bn::pHold) >= 0.5 && an.totalHeld < v - 0.02) {
            c.colour(th.text, 0.85f);
            c.rect(x + w * (float)(an.totalHeld + 1) / 2, y - 2 * usc, juce::jmax(c.hair, 1.5f * usc), h + 4 * usc);
        }
    }
    c.colour(th.dim);
    c.vline(mid, y - 2 * usc, h + 4 * usc);
    c.colour(th.text);
    c.textR(fonts.valueSmall, an.totalValid ? signedValue(an.total) : String("--"), ux(664) + wx * usc, y + h / 2);
    addHit(hTotal, ux(16), y - 4 * usc, (648 + wx) * usc, h + 8 * usc);
}

// ---- controls

// A knob: a track from 7 to 5 o'clock, filled up to the value (f: 0..1), the label above and the value below.
void BinocularEditor::knob(bn::Canvas& c, int id, float cx, float cy, float r, double f, const String& label,
                           const String& value) {
    const bool hot = hover == id || dragId == id || (id == hBands && dragId == hSelectivity);
    c.colour(th.muted);
    c.textC(fonts.label, label, cx, uy(cTop + 16));
    c.colour(th.dark ? (hot ? th.line : th.panel2) : (hot ? 0xC9DDEEu : th.line));
    c.arc(cx, cy, r, -2.356f, 2.356f, 3 * usc);
    if (f > 0.002) {
        c.colour(th.accent);
        c.arc(cx, cy, r, -2.356f, -2.356f + 4.712f * (float)f, 3 * usc);
    }
    const float a = -2.356f + 4.712f * (float)f;
    c.colour(th.text);
    c.line(cx, cy, cx + std::sin(a) * (r - 6 * usc), cy - std::cos(a) * (r - 6 * usc), 1.6f * usc);
    c.colour(th.text);
    c.textC(fonts.knobValue, value, cx, uy(cTop + 88));
    addHitCircle(id, cx, cy, r + 8 * usc);
}

// a button: switched on it is filled with the accent
void BinocularEditor::button(bn::Canvas& c, float x, float y, float w, float h, bool on, bool hot, const String& text) {
    if (on) {
        c.colour(th.accent);
        c.box(x, y, w, h, 8 * usc);
        c.colour(th.accentText);
        c.textC(fonts.tabOn, text, x + w / 2, y + h / 2);
    } else {
        c.colour(hot ? th.hover : th.panel2);
        c.box(x, y, w, h, 8 * usc);
        c.colour(th.line);
        c.frame(x, y, w, h, 8 * usc);
        c.colour(th.text);
        c.textC(fonts.small, text, x + w / 2, y + h / 2);
    }
}

// a dropdown: the setting and a small triangle
void BinocularEditor::dropdown(bn::Canvas& c, float x, float y, float w, float h, bool hot, const String& text,
                               const juce::Font& f) {
    c.colour(hot ? th.hover : th.panel2);
    c.box(x, y, w, h, 8 * usc);
    c.colour(th.line);
    c.frame(x, y, w, h, 8 * usc);
    c.colour(th.text);
    c.textC(f, text, x + (w - 12 * usc) / 2, y + h / 2);
    c.colour(th.muted);
    c.polygon({x + w - 15 * usc, y + h / 2 - 2 * usc, x + w - 9 * usc, y + h / 2 - 2 * usc, x + w - 12 * usc,
               y + h / 2 + 2 * usc});
}

// ---- knobs: each one maps its parameter onto 0..1 of its track

// where a knob stands: bands in equal steps, selectivity linear, averaging logarithmic (10 ms .. 5 s)
double BinocularEditor::knobFraction(int id) const {
    if (id == hBands)
        return proc.get(bn::pBands) / 9;
    if (id == hSelectivity)
        return proc.get(bn::pSelectivity) / 100;
    return std::log(juce::jmax(10.0, proc.get(bn::pAveraging)) / 10) / std::log(500.0);
}

// Sets a knob from 0..1 of its track. gesture = true for a single change (wheel, double-click): one undo step.
// While dragging, the gesture runs from mouseDown to mouseUp instead.
void BinocularEditor::knobSet(int id, double f, bool gesture) {
    f = juce::jlimit(0.0, 1.0, f);
    const int number = id == hBands ? bn::pBands : id == hSelectivity ? bn::pSelectivity : bn::pAveraging;
    const double v = id == hBands         ? std::floor(f * 9 + 0.5)
                     : id == hSelectivity ? std::floor(f * 1000 + 0.5) / 10
                                          : std::floor(10 * std::pow(500.0, f) + 0.5);
    if (gesture)
        proc.set(number, v);
    else {
        auto* p = proc.param(number);
        p->setValueNotifyingHost(p->convertTo0to1((float)v));
    }
}

// double-click on a knob: back to the default (64 bands, 50 %, 300 ms)
void BinocularEditor::knobDefault(int id) {
    proc.set(id == hBands         ? bn::pBands
             : id == hSelectivity ? bn::pSelectivity
                                  : bn::pAveraging,
             id == hBands         ? 7
             : id == hSelectivity ? 50
                                  : 300);
}

// The control strip under the display (correlation, mono loss, goniometer): knobs for bands and averaging, the offset
// readout, the reference curve and the hold switch. The goniometer page shows only what acts on it.
// Folded (2026-12-16, Bernd's wish "a collapsible settings section"): one slim row that keeps the readings (time
// offset, polarity) and the chevron to open it again; the display takes the room. The chevron sits at the top right
// in both states, so it is always found in the same place (on the loudness page too).
void BinocularEditor::drawControls(bn::Canvas& c) {
    if ((int)std::floor(proc.get(bn::pView) + 0.5) == 3)
        return;  // the loudness page keeps its controls in its top bar
    const float x = ux(16), w = (648 + wx) * usc, y = uy(cTop), h = cH * usc;
    const float wp = wx * usc;
    c.colour(th.panel);
    c.box(x, y, w, h, 10 * usc);
    c.colour(th.line);
    c.frame(x, y, w, h, 10 * usc);
    const bool shown = controlsShown();
    controlsToggle(c, ux(650) + wp, shown ? uy(cTop + 13) : y + h / 2);
    if (!shown) {
        // folded: "Controls" to open it, then the offset and polarity in one line
        const float my = y + h / 2;
        const float lw = bn::Canvas::width(fonts.label, "Controls");
        addHit(hControlsToggle, ux(16), y, lw + 30 * usc, h);
        c.colour(hover == hControlsToggle ? th.text : th.muted);
        c.textL(fonts.label, "Controls", ux(30), my);
        String o = "Offset --";
        if (an.offsetFound) {
            const double ms = std::fabs(an.offsetSamples) / an.sampleRate * 1000;
            o = "Offset " + (ms < 0.995 ? String(ms, 2) : ms < 9.95 ? String(ms, 1) : String(ms, 0)) + " ms";
        }
        float ix = ux(30) + lw + 26 * usc;
        c.colour(th.line);
        c.vline(ix - 13 * usc, my - 6 * usc, 12 * usc);
        addHit(hOffset, ix, y, bn::Canvas::width(fonts.small, o), h);
        c.colour(an.offsetFound ? th.text : th.dim);
        c.textL(fonts.small, o, ix, my);
        ix += bn::Canvas::width(fonts.small, o) + 16 * usc;
        if (an.offsetFound) {
            if (an.polarity < 0) {
                const float pw = bn::Canvas::width(fonts.label, "Polarity flipped") + 16 * usc;
                c.colour(th.red);
                c.box(ix, my - 8 * usc, pw, 16 * usc, 8 * usc);
                c.colour(th.dark ? th.bg : 0xFFFFFFu);
                c.textC(fonts.label, "Polarity flipped", ix + pw / 2, my);
            } else {
                c.colour(th.mint);
                c.textL(fonts.small, "Polarity OK", ix, my);
            }
        }
        // the hold state stays readable too, right of the readings
        const double hold = proc.get(bn::pHold);
        c.colour(th.dim);
        c.textR(fonts.small,
                String("Hold lows ") + (hold < 0.5   ? "off"
                                        : hold < 1.5 ? "3 s"
                                                     : "infinite"),
                ux(632) + wp, my);
        return;
    }
    const float labelY = uy(cTop + 16), by = uy(cTop + 41), bh = 22 * usc, noteY = uy(cTop + 88);
    const int view = (int)std::floor(proc.get(bn::pView) + 0.5);

    // Bands, Averaging, Offset, Reference, Hold. The goniometer page shows only what acts on it.
    const float ky = uy(cTop + 52), kr = 17 * usc;
    const bool selectivity = dragId == hSelectivity || (hover == hBands && altDown);  // Alt on Bands: selectivity
    const String v1 =
        selectivity ? "Sel. " + String((int)std::floor(proc.get(bn::pSelectivity) + 0.5)) + " %"
                    : String(Analyzer::kBandCounts[juce::jlimit(0, 9, (int)std::floor(proc.get(bn::pBands) + 0.5))]);
    const double avg = proc.get(bn::pAveraging);
    const String v3 = avg < 1000 ? String((int)std::floor(avg + 0.5)) + " ms" : String(avg / 1000, 1) + " s";
    if (view != 2)
        knob(c, hBands, ux(80), ky, kr, selectivity ? knobFraction(hSelectivity) : knobFraction(hBands), "Bands", v1);
    knob(c, hAveraging, ux(190) + std::floor(wp / 4), ky, kr, knobFraction(hAveraging), "Averaging", v3);

    // offset: info only, the audio is never moved
    const bool surround = an.channels >= 6;  // 5.1 and 7.1 (2026-12-16)
    const String first = surround ? "Lo" : "left";
    const String second = surround ? "Ro" : "right";
    const float ofx = ux(272) + std::floor(wp / 2), ofw = 140 * usc, ofy = uy(cTop + 30), ofh = 46 * usc;
    c.colour(th.muted);
    c.textC(fonts.label, "Offset", ofx + ofw / 2, labelY);
    c.colour(th.panel2);
    c.box(ofx, ofy, ofw, ofh, 8 * usc);
    if (!th.dark) {
        c.colour(th.line);
        c.frame(ofx, ofy, ofw, ofh, 8 * usc);
    }
    addHit(hOffset, ofx, ofy, ofw, ofh + 20 * usc);
    String o1, o2;
    if (an.offsetFound) {
        const double ms = std::fabs(an.offsetSamples) / an.sampleRate * 1000;
        o1 = (ms < 0.995 ? String(ms, 2) : ms < 9.95 ? String(ms, 1) : String(ms, 0)) + " ms";
        const int smp = (int)std::floor(std::fabs(an.offsetSamples) + 0.5);
        const String dot = String::fromUTF8(" \xc2\xb7 ");
        o2 = smp == 0 ? "0 samples" + dot + "in time"
                      : String(smp) + (smp == 1 ? " sample" : " samples") + dot +
                            (an.offsetSamples < 0 ? second : first) + " is late";
    } else {
        o1 = "--";
        o2 = an.totalValid ? "no clear offset" : "no signal to compare";
    }
    c.colour(an.offsetFound ? th.text : th.dim);
    c.textC(fonts.value, o1, ofx + ofw / 2, ofy + 16 * usc);
    c.colour(th.muted);
    c.textC(fonts.note, o2, ofx + ofw / 2, ofy + 35 * usc);
    if (an.offsetFound) {
        if (an.polarity < 0) {
            c.colour(th.red);
            c.box(ofx + ofw / 2 - 52 * usc, noteY - 8 * usc, 104 * usc, 16 * usc, 8 * usc);
            c.colour(th.dark ? th.bg : 0xFFFFFFu);
            c.textC(fonts.label, "Polarity flipped", ofx + ofw / 2, noteY);
        } else {
            c.colour(th.mint);
            c.textC(fonts.small, "Polarity OK", ofx + ofw / 2, noteY);
        }
    }

    // reference: capture the current curve as a line, click again to clear it (not on the goniometer page)
    if (view != 2) {
        const float rx = ux(466) + std::floor(wp * 3 / 4), rw = 80 * usc;
        c.colour(th.muted);
        c.textC(fonts.label, "Reference", rx + rw / 2, labelY);
        addHit(hReference, rx, by, rw, bh);
        button(c, rx, by, rw, bh, refOn, hover == hReference, refOn ? "Clear" : "Capture");
    }

    // hold lows: click: off / 3 s. Shift-click: infinite.
    const float hx = ux(572) + wp, hw = 80 * usc;
    const double hold = proc.get(bn::pHold);
    c.colour(th.muted);
    c.textC(fonts.label, "Hold lows", hx + hw / 2, labelY);
    addHit(hHold, hx, by, hw, bh);
    button(c, hx, by, hw, bh, hold >= 0.5, hover == hHold, hold < 0.5 ? "Off" : hold < 1.5 ? "3 s" : "Infinite");

    // reset: a quiet text button under Hold lows
    addHit(hResetPlugin, hx, noteY - 9 * usc, hw, 18 * usc);
    c.colour(hover == hResetPlugin ? th.text : th.dim);
    c.textC(fonts.note, "Reset plugin", hx + hw / 2, noteY);
}

// ---- drop-down lists

// The open list (if any), drawn over everything below it. Entries can be grouped under titles; the chosen entry is
// shown in the accent color. Clicks land in listPick().
void BinocularEditor::drawList(bn::Canvas& c) {
    if (!listOpen)
        return;

    // the entries of the list, the box it belongs to, its width and whether it opens upwards
    struct Item {
        String text;
        bool title;  // a group title (not clickable), e.g. "Broadcast"
        bool on;     // the current choice
    };

    std::vector<Item> items;
    juce::Rectangle<float> owner;
    float lw = 0;
    bool up = false;
    const auto choice = [&](int number) {
        return (int)std::floor(proc.get(number) + 0.5);
    };
    if (listOpen == 1) {
        // history span
        // the spans, then the whole mix (2026-12-16): the span entries show as chosen only while the span view is on
        const bool whole = choice(bn::pWholeMix) == 1;
        for (int k = 0; k < 7; k++)
            items.push_back({kSpanNames[k], false, !whole && k == choice(bn::pSpan)});
        items.push_back({"Whole mix", false, whole});
        owner = spanBox;
        lw = 72 * usc;
    } else if (listOpen == 2) {
        // measure mode
        for (int k = 0; k < 3; k++)
            items.push_back({kMeasureNames[k], false, k == choice(bn::pMeasure)});
        owner = measureBox;
    } else if (listOpen == 3) {
        // loudness targets, grouped
        const char* groups[3] = {"Broadcast", "Film and series", "Music streaming"};
        for (int k = 0; k < bn::kNumTargets; k++) {
            for (int g = 0; g < 3; g++)
                if (k == bn::kTargetGroupStart[g])
                    items.push_back({groups[g], true, false});
            items.push_back({kTargets[kTargetOrder[k]].name, false, kTargetOrder[k] == choice(bn::pTarget)});
        }
        owner = targetBox;
    } else if (listOpen == 4) {
        // timecode: frame rate and start hour
        items.push_back({"Frame rate", true, false});
        for (int k = 0; k < 6; k++)
            items.push_back({kFpsNames[k], false, k == choice(bn::pFps)});
        items.push_back({"Start", true, false});
        for (int k = 0; k < 3; k++)
            items.push_back({kStartNames[k], false, k == choice(bn::pTcStart)});
        owner = {tcBox.getRight() - 120 * usc, tcBox.getY(), 120 * usc, tcBox.getHeight()};
    } else if (listOpen == 6) {
        // 5.1 / 7.1 meter order
        const bool seven = an.channels == 8;
        items.push_back(
            {seven ? "ITU   L R C LFE Lss Rss Lrs Rrs" : "ITU   L R C LFE Ls Rs", false, choice(bn::pMeterOrder) == 0});
        items.push_back({seven ? "Film   L C R Lss Rss Lrs Rrs LFE" : "Film   L C R Ls Rs LFE", false,
                         choice(bn::pMeterOrder) == 1});
        owner = orderBox;
        lw = (seven ? 200 : 150) * usc;
    } else {
        // 5.1 downmix
        for (int k = 0; k < 3; k++)
            items.push_back({kDownmixNames[k], false, choice(bn::pDownmix) == k});
        owner = downmixBox;
    }

    // size and place: under the box it belongs to (the timecode list stays inside the display)
    if (lw <= 0)
        lw = owner.getWidth();
    float lh = 8 * usc;
    for (auto& it : items)
        lh += (it.title ? 18 : 20) * usc;
    const float lx = owner.getX();
    float ly = up ? owner.getY() - lh - 4 * usc : owner.getBottom() + 4 * usc;
    if (listOpen == 4)
        ly = juce::jmax(uy(dTop + 4), juce::jmin(owner.getBottom() + 4 * usc, uy(332 + ex) - lh));

    // the panel, then the entries: titles in a faint color, the current choice in blue
    c.colour(th.panel);
    c.box(lx, ly, lw, lh, 8 * usc);
    c.colour(th.line);
    c.frame(lx, ly, lw, lh, 8 * usc);
    addHit(hList, lx, ly, lw, lh);
    float iy = ly + 4 * usc;
    int k = 0;
    for (auto& it : items) {
        if (it.title) {
            c.colour(th.dim);
            c.textL(fonts.note, it.text, lx + 12 * usc, iy + 10 * usc);
            iy += 18 * usc;
            continue;
        }
        addHit(hListItem0 + k, lx, iy, lw, 20 * usc);
        if (hover == hListItem0 + k) {
            c.colour(th.hover);
            c.box(lx + 4 * usc, iy, lw - 8 * usc, 20 * usc, 6 * usc);
        }
        if (it.on) {
            c.colour(th.blue);
            c.textL(fonts.tabOn, it.text, lx + 12 * usc, iy + 10 * usc);
        } else {
            c.colour(th.text);
            c.textL(fonts.small, it.text, lx + 12 * usc, iy + 10 * usc);
        }
        iy += 20 * usc;
        k++;
    }
}

// an entry of the open list was clicked: k counts the entries (not the titles) from the top
void BinocularEditor::listPick(int k) {
    if (listOpen == 1) {
        // the eighth entry is the whole mix; a span goes back to the span view
        if (k < 7)
            proc.set(bn::pSpan, k);
        proc.set(bn::pWholeMix, k >= 7 ? 1 : 0);
    } else if (listOpen == 2)
        proc.set(bn::pMeasure, k);
    else if (listOpen == 3)
        proc.set(bn::pTarget, kTargetOrder[juce::jlimit(0, bn::kNumTargets - 1, k)]);
    else if (listOpen == 4) {
        if (k < 6)
            proc.set(bn::pFps, k);
        else
            proc.set(bn::pTcStart, k - 6);
    } else if (listOpen == 5)
        proc.set(bn::pDownmix, k);
    else if (listOpen == 6)
        proc.set(bn::pMeterOrder, k);
}

// =====================================================================================================================
//  Help, footer, status line
// =====================================================================================================================

// The help panel, over the display: a short guide, "Read Manual" and the color setting.
void BinocularEditor::drawHelp(bn::Canvas& c) {
    if (!helpOpen)
        return;
    // over the strip and the display (2026-12-16: the display alone became too short for it on the band pages)
    const float dw = (648 + wx) * usc, dh = (418 + ex) * usc;
    const float pw = juce::jmin(560 * usc, dw - 24 * usc), ph = juce::jmin(282 * usc, dh - 16 * usc);
    const float px = ux(16) + (dw - pw) / 2, py = uy(52) + (dh - ph) / 2;
    addHit(hHelpPanel, px, py, pw, ph);
    c.colour(th.panel2);
    c.box(px, py, pw, ph, 10 * usc);
    c.colour(th.line);
    c.frame(px, py, pw, ph, 10 * usc);
    c.colour(th.text);
    c.textL(fonts.helpTitle, "Binocular - Help", px + 20 * usc, py + 26 * usc);
    // close (x), top right of the panel
    addHit(hHelpClose, px + pw - 34 * usc, py + 12 * usc, 26 * usc, 26 * usc);
    c.colour(hover == hHelpClose ? th.text : th.muted);
    c.line(px + pw - 27 * usc, py + 19 * usc, px + pw - 15 * usc, py + 31 * usc, 1.4f * usc);
    c.line(px + pw - 15 * usc, py + 19 * usc, px + pw - 27 * usc, py + 31 * usc, 1.4f * usc);
    float y = py + 56 * usc;
    const float x = px + 20 * usc;
    c.colour(th.text);
    c.textL(fonts.small,
            "Correlation: how left and right relate in each band. +1 in phase, 0 unrelated, -1 out of phase.", x, y);
    y += 22 * usc;
    c.textL(fonts.small, "Mono loss: how many dB each band drops when the sides are summed to mono.", x, y);
    y += 22 * usc;
    c.textL(fonts.small, "Goniometer: the stereo image as a trace, the correlation of the full signal below.", x, y);
    y += 22 * usc;
    c.textL(fonts.small, "Loudness: momentary, short-term, integrated, range and true peak against a target. The graph",
            x, y);
    y += 16 * usc;
    c.textL(fonts.small, "shows the history, as much time as set top left. Timecode measures by the DAW position.", x,
            y);
    y += 22 * usc;
    c.textL(fonts.small, "On a 5.1 or 7.1 track Binocular switches by itself and measures all the channels.", x, y);
    y += 22 * usc;
    c.textL(fonts.small, "Keys: R new measurement, P pause, C controls, S settings, 1 to 4 the pages, Esc closes.", x,
            y);
    y += 22 * usc;
    c.colour(th.muted);
    c.textL(fonts.small, "Move the mouse over any control: its explanation shows at the bottom left.", x, y);
    // Read Manual
    const float mw = 120 * usc, mh = 24 * usc, mx = px + pw - mw - 20 * usc, my = py + ph - mh - 16 * usc;
    addHit(hManual, mx, my, mw, mh);
    c.colour(hover == hManual ? Theme::mix(th.accent, 0xFFFFFF, 0.25) : th.accent);
    c.box(mx, my, mw, mh, mh / 2);
    c.colour(th.accentText);
    c.textC(fonts.tabOn, "Read Manual", mx + mw / 2, my + mh / 2);
    // colors, size and look: in the settings (the gear); 2026-12-16 the colors button moved there from here
    c.colour(th.muted);
    c.textL(fonts.small, "Window size, look, colors and the DAW transport: the gear in the header.", x, my + mh / 2);
}

// The settings panel (the gear in the header), over the strip and the display like the help:
//   Window size   Small / Medium / Large (or drag the corner)
//   Look          Standard / High contrast / Dark room
//   Colors        Standard / Colorblind-safe
//   DAW stops     Keep running / Hold the picture
//   DAW plays     Go on / New measurement
//   and the keys.
// 2026-12-16 (Bernd's wishes: scalable window for mixer screens and laptops, high contrast and dark room, coupling to
// the DAW transport, a calm main view): these are set once per room or project, not during the mix, so they sit in
// one panel instead of in the main view.
void BinocularEditor::drawSettings(bn::Canvas& c) {
    if (!settingsOpen)
        return;
    const float dw = (648 + wx) * usc, dh = (418 + ex) * usc;
    // 296 units high since 2026-12-18 (one more row: the loudness bars)
    const float pw = juce::jmin(560 * usc, dw - 24 * usc), ph = juce::jmin(296 * usc, dh - 16 * usc);
    const float px = ux(16) + (dw - pw) / 2, py = uy(52) + (dh - ph) / 2;
    addHit(hSettingsPanel, px, py, pw, ph);
    c.colour(th.panel2);
    c.box(px, py, pw, ph, 10 * usc);
    c.colour(th.line);
    c.frame(px, py, pw, ph, 10 * usc);
    c.colour(th.text);
    c.textL(fonts.helpTitle, "Settings", px + 20 * usc, py + 26 * usc);
    addHit(hSettingsClose, px + pw - 34 * usc, py + 12 * usc, 26 * usc, 26 * usc);
    c.colour(hover == hSettingsClose ? th.text : th.muted);
    c.line(px + pw - 27 * usc, py + 19 * usc, px + pw - 15 * usc, py + 31 * usc, 1.4f * usc);
    c.line(px + pw - 15 * usc, py + 19 * usc, px + pw - 27 * usc, py + 31 * usc, 1.4f * usc);

    // the rows: a label, then the choices as one segmented control
    const float lx = px + 20 * usc, cx = px + 150 * usc;
    float y = py + 58 * usc;
    const auto row = [&](const char* label) {
        c.colour(th.muted);
        c.textL(fonts.label, label, lx, y);
    };
    const auto choice = [&](int number) {
        return (int)std::floor(proc.get(number) + 0.5);
    };

    // window size: which preset the window has now (none while dragged to another size); a preset larger than the
    // screen is greyed out (2026-12-18: XL does not fit on a laptop, and a window larger than the screen hides its
    // own corner, so it could not be made smaller again by dragging)
    int sizeOn = -1, sizeOff = 0;
    for (int k = 0; k < 4; k++) {
        if (std::abs(getWidth() - kSizes[k][0]) <= 2 && std::abs(getHeight() - kSizes[k][1]) <= 2)
            sizeOn = k;
        if (!sizeFits(k))
            sizeOff |= 1 << k;
    }
    static const char* sizeNames[4] = {"Small", "Medium", "Large", "XL"};
    row("Window size");
    segmented(c, hSize0, cx, y, sizeNames, 4, sizeOn, sizeOff);
    y += 34 * usc;

    static const char* lookNames[3] = {"Standard", "High contrast", "Dark room"};
    row("Look");
    segmented(c, hLook0, cx, y, lookNames, 3, choice(bn::pLook));
    y += 34 * usc;

    static const char* colorNames[2] = {"Standard", "Colorblind-safe"};
    row("Colors");
    segmented(c, hColor0, cx, y, colorNames, 2, choice(bn::pColors));
    y += 34 * usc;

    static const char* stopNames[2] = {"Keep running", "Hold the picture"};
    row("When the DAW stops");
    segmented(c, hStop0, cx, y, stopNames, 2, choice(bn::pOnStop));
    y += 34 * usc;

    static const char* playNames[2] = {"Go on", "New measurement"};
    row("When the DAW plays");
    segmented(c, hPlay0, cx, y, playNames, 2, choice(bn::pOnPlay));
    y += 34 * usc;

    // the loudness bars next to the graph: M always, S and I each on or off (2026-12-18, Bernd's wish). Two
    // separate switches rather than one choice, because both may be on or off.
    row("Loudness bars");
    {
        const float bw = 92 * usc, bh = 22 * usc;
        const bool s1 = proc.get(bn::pMeterS) >= 0.5, i1 = proc.get(bn::pMeterI) >= 0.5;
        addHit(hBarToggleS, cx, y - bh / 2, bw, bh);
        button(c, cx, y - bh / 2, bw, bh, s1, hover == hBarToggleS, "Short-term");
        addHit(hBarToggleI, cx + bw + 8 * usc, y - bh / 2, bw, bh);
        button(c, cx + bw + 8 * usc, y - bh / 2, bw, bh, i1, hover == hBarToggleI, "Integrated");
        c.colour(th.dim);
        c.textL(fonts.note, "Momentary is always shown", cx + 2 * bw + 22 * usc, y);
    }
    y += 34 * usc;

    // the keys, as a reminder
    c.colour(th.dim);
    c.textL(fonts.note, "Keys: R new measurement   P pause   C controls   S settings   1 to 4 pages   Esc closes", lx,
            py + ph - 20 * usc);
}

// A choice of 2 or 3 as one row of joined buttons (like the page tabs): the one that is on is filled with the accent.
// The ids are id0, id0 + 1, ... in the order of the labels; on = -1: none is on.
void BinocularEditor::segmented(bn::Canvas& c, int id0, float x, float y, const char* const* labels, int n, int on,
                                int disabled) {
    const float bw = (n >= 4 ? 84 : 92) * usc, bh = 22 * usc;  // four entries a little narrower, so they fit
    c.colour(th.panel);
    c.box(x, y - bh / 2 - 2 * usc, n * bw + 4 * usc, bh + 4 * usc, (bh + 4 * usc) / 2);
    c.colour(th.line);
    c.frame(x, y - bh / 2 - 2 * usc, n * bw + 4 * usc, bh + 4 * usc, (bh + 4 * usc) / 2);
    for (int k = 0; k < n; k++) {
        const float sx = x + 2 * usc + k * bw;
        if (disabled & (1 << k)) {
            c.colour(th.dim, 0.6f);
            c.textC(fonts.small, labels[k], sx + bw / 2, y);
            continue;  // no hit area: it cannot be picked
        }
        addHit(id0 + k, sx, y - bh / 2, bw, bh);
        if (k == on) {
            c.colour(th.accent);
            c.box(sx, y - bh / 2, bw, bh, bh / 2);
            c.colour(th.accentText);
            c.textC(fonts.tabOn, labels[k], sx + bw / 2, y);
        } else {
            if (hover == id0 + k) {
                c.colour(th.hover);
                c.box(sx, y - bh / 2, bw, bh, bh / 2);
            }
            c.colour(hover == id0 + k ? th.text : th.muted);
            c.textC(fonts.small, labels[k], sx + bw / 2, y);
        }
    }
}

// Whether window size preset k fits inside the usable area of the screen the window is on (with room for the host's
// title bar). Without a screen (the screenshot tool) every size fits.
bool BinocularEditor::sizeFits(int k) const {
    const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
    if (d == nullptr)
        return true;
    return kSizes[k][0] <= d->userArea.getWidth() && kSizes[k][1] + 60 <= d->userArea.getHeight();
}

// The chevron that folds the controls away (pointing up) or opens them again (pointing down), at (cx, cy).
void BinocularEditor::controlsToggle(bn::Canvas& c, float cx, float cy) {
    const bool shown = controlsShown();
    addHit(hControlsToggle, cx - 11 * usc, cy - 10 * usc, 22 * usc, 20 * usc);
    const bool hot = hover == hControlsToggle;
    if (hot) {
        c.colour(th.hover);
        c.disc(cx, cy, 9 * usc);
    }
    c.colour(hot ? th.text : th.muted);
    const float d = shown ? -1.0f : 1.0f;  // up or down
    c.line(cx - 4 * usc, cy - d * 2 * usc, cx, cy + d * 2 * usc, 1.5f * usc);
    c.line(cx, cy + d * 2 * usc, cx + 4 * usc, cy - d * 2 * usc, 1.5f * usc);
}

// The footer, the same in every dmajorsound plug-in: version, the update note (when there is a newer version), and
// the dmajorsound mark.
void BinocularEditor::drawFooter(bn::Canvas& c) {
    const float wp = wx * usc;
    c.colour(th.line);
    c.hline(ux(16), uy(496 + ex), (648 + wx) * usc);
    const float fy = uy(508 + ex);
    // the error log, at the left before the version (only when it has entries). It keeps quiet during work: small
    // errors (a failed update download, unreadable project settings) only show a grey dot and "Log". Serious problems
    // (a crash, an exception) show a red dot and "1 problem"; the dot blinks slowly for 10 s when the problem is
    // found (or the window opens with it), then stays red until the menu has been opened. A click opens the menu.
    // History (Bernd's wishes, PR 1, 2026-12-14): first right of the footer next to the dmajorsound mark, blinking
    // for every new entry; moved here "left of the version number, not next to the logo"; then "only blink for
    // serious problems, it must not distract while working": hence grey for small errors and a blink limited to 10 s
    // (rejected: blinking until clicked, which keeps pulling the eye during a mix).
    float versionX = ux(16);
    if (const int count = bn::logCount(); count > 0) {
        const int severe = bn::logUnseenSevere();
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (severe > lastSevere)
            blinkUntil = now + 10000;  // a new serious problem: blink for 10 s
        lastSevere = severe;
        const String t = severe > 0 ? String(severe) + (severe == 1 ? " problem" : " problems") : String("Log");
        const float tw = bn::Canvas::width(fonts.note, t);
        const float r = 3.5f * usc, dx = ux(16);
        addHit(hLog, dx - 4 * usc, fy - 9 * usc, tw + 19 * usc, 18 * usc);
        const bool hot = hover == hLog;
        if (severe > 0) {
            c.colour(0xF06E6E);
            if (now < blinkUntil && ((int)std::floor(now / 800.0)) % 2 == 1)
                c.ring(dx + r, fy, r, c.hair * 1.5f);  // blinking: off every other 0.8 s
            else
                c.disc(dx + r, fy, r);
            c.colour(th.dark ? 0xFF7A6Eu : 0xC8423Bu);
        } else {
            c.colour(hot ? th.text : th.muted);
            c.disc(dx + r, fy, r * 0.8f);
            c.colour(hot ? th.text : th.dim);
        }
        c.textL(fonts.note, t, dx + 11 * usc, fy);
        versionX = dx + 11 * usc + tw + 14 * usc;
    }
    c.colour(th.dim);
    c.textL(fonts.note, kVersionText, versionX, fy);
    // right: the dmajorsound mark in the corner, dmajorsound.com to its left
    static juce::Image mark;
    if (!mark.isValid()) {
        mark = juce::Image(juce::Image::SingleChannel, 48, 32, true);
        juce::Image::BitmapData bd(mark, juce::Image::BitmapData::writeOnly);
        for (int r = 0; r < 32; r++)
            for (int col = 0; col < 48; col++) {
                const char ch = bn::kMark2[r][col];
                const int v = ch <= '9' ? ch - '0' : ch - 'a' + 10;
                *bd.getPixelPointer(col, r) = (juce::uint8)(v * 17);
            }
    }
    const float mw = 24 * usc, mh = 16 * usc, mr = ux(656) + wp;  // clear of the window resize corner
    addHit(hMark, mr - mw, fy - mh / 2, mw, mh);
    c.colour(th.muted);
    c.g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    c.g.drawImage(mark, juce::Rectangle<float>(mr - mw, fy - mh / 2, mw, mh), juce::RectanglePlacement::stretchToFit,
                  true);

    const String site = "dmajorsound.com";
    const float siteRight = mr - mw - 8 * usc;
    c.colour(th.dim);
    c.textR(fonts.note, site, siteRight, fy);

    // a newer Binocular (as in OLAAF 0.8.7), right-aligned left of dmajorsound.com, a light red dot:
    //   "x.y.z is out" (blinks) - click downloads and installs; "Downloading x.y.z ... 42%" (a ring);
    //   "x.y.z downloaded" - click installs; "Download failed" - click tries again. Right-click: the menu.
    const int ver = bn::updateNewerVersion();
    if (ver > 0) {
        double prog = 0;
        const int st = bn::updateDownloadState(&prog, nullptr, nullptr);
        const String v = String(ver / 10000) + "." + String(ver / 100 % 100) + "." + String(ver % 100);
        const String ell = String::fromUTF8(" \xe2\x80\xa6");
        const String t =
            st == 1   ? (prog >= 0 ? "Downloading " + v + ell + " " + String((int)std::floor(prog * 100 + 0.5)) + "%"
                                   : "Downloading " + v + ell)
            : st == 2 ? v + " downloaded"
            : st == 3 ? String("Download failed")
                      : v + " is out";
        const float tw = bn::Canvas::width(fonts.note, t);
        const float right = siteRight - bn::Canvas::width(fonts.note, site) - 16 * usc;
        const float dx = right - tw - 11 * usc;
        addHit(hUpdate, dx - 4 * usc, fy - 9 * usc, tw + 19 * usc, 18 * usc);
        c.colour(0xF06E6E);
        const float r = 3.5f * usc, cx = dx + r;
        // downloading: a ring that fills up
        if (st == 1) {
            if (prog >= 0.5)
                c.disc(cx, fy, r);
            else
                c.ring(cx, fy, r, c.hair * 1.5f);
        } else if (st == 2 || st == 3)
            c.disc(cx, fy, r);  // there or failed: a full dot
        else if (((int)std::floor(juce::Time::getMillisecondCounterHiRes() / 700.0)) % 2 == 0)
            c.disc(cx, fy, r);  // blinks every 0.7 s
        else
            c.ring(cx, fy, r, c.hair * 1.5f);
        c.colour(th.dark ? 0xFF7A6Eu : 0xC8423Bu);
        c.textL(fonts.note, t, dx + 11 * usc, fy);
    }
}

// The status line, above the footer: one sentence about whatever is under the pointer. Without a pointer, what the
// meter is doing right now (measuring, paused, waiting for playback).
void BinocularEditor::drawStatus(bn::Canvas& c) {
    const float x = ux(16), y = uy(483 + ex);
    const int view = (int)std::floor(proc.get(bn::pView) + 0.5);
    const bool frozen = paused(), dark = th.dark, surround = an.channels >= 6;  // 5.1 or 7.1
    const int measure = (int)std::floor(proc.get(bn::pMeasure) + 0.5);
    const bool selectivity = dragId == hSelectivity || (hover == hBands && altDown);
    String s;
    juce::uint32 col = th.text;
    const int hv = hover;

    // ---- one sentence for whatever the pointer is over (controls, header, pages, lists, readings)
    // (the spec check, the whole-mix graph and the report button explain themselves in PluginEditorLoudness.cpp)
    if (const String ls = loudnessStatus(hv); ls.isNotEmpty())
        s = ls;
    else if (hv == hBands)
        s = selectivity
                ? "Selectivity (Alt-drag): higher makes each band narrower and sharper, lower blends neighbors."
                : "Bands: how many frequency bands the meter splits the signal into. Alt-drag sets the selectivity.";
    else if (hv == hAveraging)
        s = "Averaging: mids and highs need at least 0.1 s, the bass about 0.3 s.";
    else if (hv == hHold)
        s = "Hold lows: keeps the lowest reading of each band for 3 s. Shift-click holds until you click the display.";
    else if (hv == hPower)
        s = frozen ? "Off: the meter shows its last picture. Click to switch it on."
                   : "On: the meter runs. Off keeps the last picture to read it. The audio always passes untouched.";
    else if (hv == hSurroundTag)
        s = an.channels == 8 ? "7.1: Binocular found a 7.1 track and measures all eight channels. On a stereo track it "
                               "measures stereo."
            : surround
                ? "5.1: Binocular found a 5.1 track and measures all six channels. On a stereo track it measures "
                  "stereo."
                : "Stereo: Binocular found a stereo track. On a 5.1 or 7.1 track it switches by itself.";
    else if (hv == hTheme)
        s = th.look == 2 ? "Dark room. Click for the standard look."
            : dark       ? "Dark mode. Click for light."
                         : "Light mode. Click for dark.";
    else if (hv == hHelp)
        s = helpOpen ? "Help: click to close it." : "Help: a short guide and the manual.";
    else if (hv == hManual)
        s = "Read Manual: opens the Binocular manual on dmajorsound.com in your browser.";
    else if (hv == hHelpPanel)
        s = "Esc or the x closes the help.";
    else if (hv == hHelpClose)
        s = "Close the help.";
    else if (hv == hUpdate) {
        const int ver = bn::updateNewerVersion();
        const String v = String(ver / 10000) + "." + String(ver / 100 % 100) + "." + String(ver % 100);
        const int st = bn::updateDownloadState(nullptr, nullptr, nullptr);
        const int err = bn::updateDownloadError();
        if (st == 1)
            s = "Binocular " + v + " is coming from GitHub into your download folder.";
        else if (st == 2)
            s = "Binocular " + v +
                " is in your download folder. Click to install it (quit your DAW before you click Install). "
                "Right-click for more.";
        else if (st == 3)
            s = "Binocular " + v + " could not be downloaded (" +
                String(err == 1   ? "no connection"
                       : err == 2 ? "GitHub answered with an error"
                       : err == 3 ? "nothing came for 30 seconds"
                       : err == 4 ? "it arrived incomplete"
                       : err == 5 ? "the download folder cannot be written to"
                                  : "unknown") +
                "). Click to try again, right-click to open the page instead.";
        else if (!bn::updateAssetUrl().empty())
            s = "Binocular " + v +
                " is out. Click to download and install it. Right-click: download only, the download folder, what's "
                "new.";
        else
            s = "Binocular " + v + " is out. Click to open the download page.";
    } else if (hv == hLog) {
        const int severe = bn::logUnseenSevere(), count = bn::logCount();
        s = (severe > 0 ? String(severe) +
                              (severe == 1 ? " serious problem (a crash or a program error)"
                                           : " serious problems (crashes or program errors)") +
                              " in the error log"
                        : "Error log: " + String(count) + (count == 1 ? " entry" : " entries")) +
            ". Click to export it or send it to support@dmajorsound.com.";
    } else if (hv == hResetPlugin)
        s = "Reset plugin: every setting back to its default, holds, reference and loudness cleared.";
    else if (hv == hTabCorr)
        s = "Correlation: +1 in phase, 0 unrelated, -1 out of phase.";
    else if (hv == hTabMono)
        s = "Mono loss: how many dB each band drops when the two sides are summed to mono.";
    else if (hv == hTabGonio)
        s = surround ? "Goniometer: in 5.1 and 7.1 a vectorscope of all the speakers. Correlation stays below."
                     : "Goniometer: the stereo image as a trace. Correlation stays below.";
    else if (hv == hTabLoud)
        s = "Loudness: momentary, short-term, integrated, range and true peak, with a graph of the history.";
    else if (hv == hGonio)
        s = "Upright line: mono. Lying flat: out of phase. Round cloud: wide and unrelated. Leaning: one side louder.";
    else if (hv == hBalance)
        s = an.channels == 8 ? "Left / right: L, Lss and Lrs against R, Rss and Rrs."
            : surround       ? "Left / right: L and Ls against R and Rs."
                             : "Balance: how much louder one side is than the other.";
    else if (hv == hFrontRear)
        s = an.channels == 8 ? "Front / rear: L, C and R against the four surrounds."
                             : "Front / rear: L, C and R against Ls and Rs.";
    else if (hv == hVector)
        s = "Vectorscope: where the sound comes from. Blue shape: the level of each speaker. Trace: at the edge one "
            "speaker, in the middle all.";
    else if (hv == hWidth)
        s = "Width: side against mid. Very low is mono, around 0 dB is very wide, above 0 dB the sides work against "
            "each other.";
    else if (hv == hRange)
        s = "Range: how deep the mono loss scale reaches. Click for 24, 48 or 96 dB.";
    else if (hv == hReference)
        s = refOn ? "Reference: click to clear the line."
                  : "Reference: keeps the current curve as a line, to compare before and after.";
    else if (hv == hOffset)
        s = "Offset: the time shift between the two sides, found across the spectrum. Info only, the audio is not "
            "moved.";
    else if (hv == hTarget) {
        const Target& tg = bn::targetAt(proc.get(bn::pTarget));
        s = String(tg.name) + ": " + String::fromUTF8(tg.note) +
            (tg.dialog ? ". Dialog found by Binocular; for delivery, check with Dolby's meter." : ".");
    } else if (listOpen == 3 && hv >= hListItem0 && hv < hListItem0 + bn::kNumTargets)
        s = String::fromUTF8(kTargets[kTargetOrder[hv - hListItem0]].note);
    else if (hv == hMaxMomentary)
        s = "Momentary max: the loudest 400 ms since the last reset.";
    else if (hv == hMaxShort)
        s = "Short-term max: the loudest 3 seconds since the last reset. Some specs limit it, e.g. for commercials.";
    else if (hv == hTimecode || (listOpen == 4 && hv >= hListItem0 && hv <= hListItem0 + 8))
        s = "Timecode: the DAW position at the chosen frame rate, plus a start hour. Click to set them.";
    else if (hv == hDownmix || (listOpen == 5 && hv >= hListItem0 && hv <= hListItem0 + 2))
        s = "Downmix: how Lo/Ro are made. ITU-R BS.775: C and surrounds -3 dB, no LFE. Modern: also LFE at -10 dB. "
            "Manual: own gains.";
    else if (hv == hDmxCentre)
        s = "Center into Lo and Ro. Drag up or down, Shift for fine steps, double-click for -3 dB.";
    else if (hv == hDmxSurround)
        s = "Ls into Lo and Rs into Ro. Drag up or down, Shift for fine steps, double-click for -3 dB.";
    else if (hv == hDmxLfe)
        s = "LFE into Lo and Ro. All the way down is off. Double-click: off.";
    else if (hv == hMeterOrder || (listOpen == 6 && hv >= hListItem0 && hv <= hListItem0 + 1))
        s = "Meter order: ITU (L R C LFE Ls Rs) or film (L C R Ls Rs LFE). Only the order on screen changes.";
    else if (hv == hColors || hv == hColor0 || hv == hColor0 + 1)
        s = "Colors: Colorblind-safe uses a palette that stays apart with red-green color blindness.";
    // ---- the readings strip and the settings (2026-12-16)
    else if (hv == hStrip0)
        s = "Momentary: the loudness of the last 400 ms. Click for the loudness page. R starts a new measurement.";
    else if (hv == hStrip0 + 1)
        s = "Short-term: the loudness of the last 3 seconds. Click for the loudness page.";
    else if (hv == hStrip0 + 2)
        s = "Integrated: everything measured since the last reset" +
            String(surround ? " (all of the 5.1, surrounds +1.5 dB, no LFE)" : "") +
            ", with the EBU R128 gates. R starts a new measurement.";
    else if (hv == hVerdict)
        s = verdictText[0] + " Click for the loudness page, where the target is chosen.";
    else if (hv == hPausedTag)
        s = proc.get(bn::pFreeze) >= 0.5 ? "Paused: the meter holds its picture. Click (or P) to go on."
                                         : "Held: the DAW has stopped, the picture stays until it plays again. "
                                           "Change it in the settings.";
    else if (hv == hSettings)
        s = settingsOpen ? "Settings: click to close them." : "Settings: window size, look, colors, DAW transport.";
    else if (hv == hSettingsClose)
        s = "Close the settings.";
    else if (hv == hSettingsPanel)
        s = "Esc or the x closes the settings.";
    else if (hv >= hSize0 && hv <= hSize0 + 3)
        s = String(hv == hSize0       ? "Small: 510 x 390, for a laptop next to the DAW (the smallest size)."
                   : hv == hSize0 + 1 ? "Medium: 680 x 520, the standard size."
                   : hv == hSize0 + 2 ? "Large: 1020 x 780, readable from the mixing position."
                                      : "XL: 1360 x 1040, for a large screen or a 4K monitor.") +
            " Dragging the corner gives any size between.";
    else if (hv == hLook0)
        s = "Standard: the calm look, dark or light (the moon or sun in the header).";
    else if (hv == hLook0 + 1)
        s = "High contrast: black or white ground, full-strength text and colors. For bright rooms and projectors.";
    else if (hv == hLook0 + 2)
        s = "Dark room: always dark, soft gray text, muted colors. Never glares on a darkened stage.";
    else if (hv == hStop0)
        s = "When the DAW stops, the meter keeps running (the bands fall back to nothing).";
    else if (hv == hStop0 + 1)
        s = "When the DAW stops, the meter holds its last picture until the DAW plays again.";
    else if (hv == hPlay0)
        s = "When the DAW starts, the loudness measurement goes on where it was.";
    else if (hv == hPlay0 + 1)
        s = "When the DAW starts, a new loudness measurement begins (not in Timecode mode, which replaces by "
            "position).";
    else if (hv == hBarI)
        s = "Integrated: everything measured since the last reset, on the same scale as M and S. Hide it in the "
            "settings.";
    else if (hv == hBarToggleS)
        s = "Short-term bar next to the graph: on or off.";
    else if (hv == hBarToggleI)
        s = "Integrated bar next to the graph: on or off. It shows how far the whole mix sits from the target line.";
    else if (hv == hSpecLight)
        s = String("Spec check: ") +
            (specLight == bn::Light::green   ? "everything meets the target."
             : specLight == bn::Light::amber ? "something to check (amber)."
             : specLight == bn::Light::red   ? "something is outside the target (red)."
                                             : "nothing measured yet.") +
            " Click for the spec check on the loudness page.";
    else if (hv == hControlsToggle)
        s = controlsShown() ? "Hide the controls: more room for the display. Key: C." : "Show the controls. Key: C.";
    else if (hv == hMeasure || (listOpen == 2 && hv >= hListItem0 && hv <= hListItem0 + 2))
        s = "Measure: Always (everything that comes in), Playback (only while the DAW plays) or Timecode (by DAW "
            "position).";
    else if (hv == hLoudReset)
        s = "Reset: starts a new loudness measurement. Momentary, short-term, integrated, range, true peak and "
            "history.";
    else if (hv == hSpan || (listOpen == 1 && hv >= hListItem0 && hv <= hListItem0 + 7))
        s = "History: how much time the graph shows, from 1 minute up to 5 hours, or the whole mix with its outliers.";
    else if (hv == hHistory)
        s = "History: loudness over time, now on the right. Mouse wheel zooms the scale, Shift-wheel the time span.";
    else if (hv == hReading0)
        s = "Momentary: the loudness of the last 400 ms. The M meter next to the graph shows it too.";
    else if (hv == hReading0 + 1)
        s = "Short-term: the loudness of the last 3 seconds. The S meter next to the graph shows it too.";
    else if (hv == hReading0 + 2)
        s = verdictText[0] + (an.channels == 8 ? " Integrated: all of the 7.1, EBU R128 gates; side surrounds +1.5 dB, "
                                                 "rears 0 dB (ITU-R BS.1770), no LFE."
                              : surround ? " Integrated: all of the 5.1, EBU R128 gates; surrounds +1.5 dB, no LFE."
                                         : " Integrated: everything measured, with the EBU R128 gates.");
    else if (hv == hReading0 + 3)
        s = "Dialog: the loudness of the parts Binocular hears as dialog, and their share. Its own detector, close to "
            "Dolby's, not the same.";
    else if (hv == hReading0 + 4)
        s = verdictText[2] + " How far the quiet and loud parts lie apart (EBU Tech 3342, 10th to 95th percentile).";
    else if (hv == hReading0 + 5)
        s = verdictText[1] + " The highest peak, also between the samples (ITU-R BS.1770).";
    else if (hv == hReading0 + 6)
        s = "Measured: how long this measurement has run. Reset starts a new one.";
    else if (hv == hShowGraph)
        s = "Graph: shows or hides the loudness history.";
    else if (hv == hShowMeters)
        s = "Meters: shows or hides the loudness meters (M, S) and the true peak meters.";
    else if (hv == hLoudScale)
        s = "Loudness scale: mouse wheel zooms (12 to 48 LU around the target). Double-click: 32 LU.";
    else if (hv == hPeaks)
        s = an.channels == 8 ? "Peak meters: the eight channels in dBFS, true peak. Red is above the target's limit."
            : surround       ? "Peak meters: the six channels in dBFS, true peak. Red is above the target's limit."
                       : "Peak meters: left and right in dBFS, true peak (also between the samples). Red is above the "
                         "target's limit.";
    else if (hv == hBandsArea && hoverBand >= 0) {
        // the band under the pointer: its frequency range and its readings
        const int b = hoverBand;
        const String head = frequency(an.centerHz[(size_t)b]) + " (" +
                            frequency(an.lowHz * std::pow(an.highHz / an.lowHz, (double)b / an.bands)) + " to " +
                            frequency(an.lowHz * std::pow(an.highHz / an.lowHz, (double)(b + 1) / an.bands)) + "): ";
        if (an.hasSignal[(size_t)b])
            s = head + signedValue(an.corr[(size_t)b]) + ", mono " + oneDecimal(an.monoLoss[(size_t)b]) +
                " dB, level " + String((int)std::floor(an.level[(size_t)b] + 0.5)) + " dB." +
                (proc.get(bn::pHold) >= 0.5 ? " Click clears the lows." : "");
        else
            s = head + "nothing to compare in this band.";
    } else if (hv == hTotal)
        s = "Total: the full signal, as on a classic correlation meter. Click clears the low.";

    // ---- nothing under the pointer: what the meter is doing, or what the page shows
    else if (frozen)
        s = proc.get(bn::pFreeze) >= 0.5 ? "Off: the display holds still. Move over it to read it, switch on to go on."
                                         : "Held: the DAW has stopped. The picture stays until it plays again.";
    else if (view == 3)
        s = measure >= 2
                ? "Timecode: only what plays is measured, by its position in the DAW. Playing a part again replaces it."
            : measure >= 1 ? "Playback: measures while the DAW plays and pauses when it stops."
                           : "Always: measures everything that comes in, also when the DAW stands still.";
    else if (an.offsetFound && an.polarity < 0) {
        col = th.red;
        s = "Polarity flipped: the two sides work against each other. Flip the phase of one side.";
    } else if ((an.levelL > -100) != (an.levelR > -100))
        s = "Only one side carries signal, so there is nothing to compare.";
    else
        s = view == 2 && surround ? String(an.channels == 8 ? "7.1" : "5.1") +
                                        " vectorscope: the speakers around you, their levels as a shape, the trace "
                                        "shows where the sound sits."
            : view == 2 ? "Goniometer: the trace takes the color of the correlation. The bar below is the correlation "
                          "of the full signal."
            : view == 1 ? "Mono loss: 0 dB keeps its level in mono, -3 dB is two unrelated sides, deeper means the "
                          "sides cancel."
                        : "+1 in phase, 0 unrelated, -1 out of phase (cancels in mono). Mint and blue hold up in mono, "
                          "coral and red lose level.";
    c.colour(col);
    c.textL(fonts.small, s, x, y);
}

// =====================================================================================================================
//  Mouse and keys
// =====================================================================================================================

// A click acts on the id under the pointer. An open list takes the click first; a click elsewhere closes it.
void BinocularEditor::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    mousePos = e.position;
    const int id = hitAt(e.position);
    if (listOpen) {
        // an open list: a click picks an item or closes it, nothing below reacts
        if (id >= hListItem0 && id < hListItem0 + kListItems)
            listPick(id - hListItem0);
        const int owner = id == hSpan         ? 1
                          : id == hMeasure    ? 2
                          : id == hTarget     ? 3
                          : id == hTimecode   ? 4
                          : id == hDownmix    ? 5
                          : id == hMeterOrder ? 6
                                              : 0;
        listOpen = owner && owner != listOpen ? owner : 0;
        repaint();
        return;
    }

    // right-click: only the update note has a menu
    if (e.mods.isRightButtonDown()) {
        if (id == hUpdate)
            updateMenu();
        else if (id == hLog)
            logMenu();
        return;
    }

    // clicking the display (or changing the hold) starts the held lows again
    const auto clear = [this] {
        an.clearLows = true;
    };

    switch (id) {
    // ---- knobs: drag to turn, double-click (or Cmd/Ctrl-click) for the default
    case hBands:
    case hAveraging: {
        const int k = (id == hBands && e.mods.isAltDown()) ? (int)hSelectivity : id;  // Alt on Bands: selectivity
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (e.mods.isCommandDown() || (k == lastClickId && now - lastClickTime < 0.3)) {
            knobDefault(k);
            dragId = 0;
        } else {
            dragId = k;
            dragY = e.position.y;
            dragValue = knobFraction(k);
            proc.param(k == hBands         ? bn::pBands
                       : k == hSelectivity ? bn::pSelectivity
                                           : bn::pAveraging)
                ->beginChangeGesture();
        }
        lastClickId = k;
        lastClickTime = now;
        break;
    }
    // ---- buttons
    case hHold: {
        // click: off / 3 s; Shift-click: infinite hold
        const double h = proc.get(bn::pHold);
        proc.set(bn::pHold, e.mods.isShiftDown() ? (h >= 1.5 ? 1 : 2) : (h >= 0.5 ? 0 : 1));
        clear();
        break;
    }
    case hHelp:
        helpOpen = !helpOpen;
        settingsOpen = false;
        break;
    // ---- the settings panel (2026-12-16)
    case hSettings:
        settingsOpen = !settingsOpen;
        helpOpen = false;
        break;
    case hSettingsClose:
        settingsOpen = false;
        break;
    case hSize0:
    case hSize0 + 1:
    case hSize0 + 2:
    case hSize0 + 3: {
        // the window sizes (kSizes). 2026-12-16 (Bernd's wish: "for mixer screens and laptops"): one click instead
        // of dragging the corner to a size that fits. Free resizing stays. XL since 2026-12-18.
        setSize(kSizes[id - hSize0][0], kSizes[id - hSize0][1]);
        break;
    }
    case hLook0:
    case hLook0 + 1:
    case hLook0 + 2:
        proc.set(bn::pLook, id - hLook0);
        break;
    case hColor0:
    case hColor0 + 1:
        proc.set(bn::pColors, id - hColor0);
        break;
    case hStop0:
    case hStop0 + 1:
        proc.set(bn::pOnStop, id - hStop0);
        break;
    case hPlay0:
    case hPlay0 + 1:
        proc.set(bn::pOnPlay, id - hPlay0);
        break;
    case hControlsToggle:
        proc.set(bn::pControls, controlsShown() ? 1 : 0);
        break;
    case hBarToggleS:
        proc.set(bn::pMeterS, proc.get(bn::pMeterS) >= 0.5 ? 0 : 1);
        break;
    case hBarToggleI:
        proc.set(bn::pMeterI, proc.get(bn::pMeterI) >= 0.5 ? 0 : 1);
        break;
    case hSpecLight:
        // the lamp leads to the loudness page with its spec panel open
        proc.set(bn::pView, 3);
        if (proc.get(bn::pShowSpec) < 0.5)
            proc.set(bn::pShowSpec, 1);
        break;
    case hStrip0:
    case hStrip0 + 1:
    case hStrip0 + 2:
    case hVerdict:
        proc.set(bn::pView, 3);  // the readings lead to the loudness page
        break;
    case hPausedTag:
        if (proc.get(bn::pFreeze) >= 0.5)
            proc.set(bn::pFreeze, 0);  // "Paused": switch on again ("Held" ends when the DAW plays)
        break;
    case hManual:
        bn::openWebPage(kManualUrl);
        break;
    case hHelpClose:
        helpOpen = false;
        break;
    case hUpdate:
        updateClick();
        break;
    case hLog:
        logMenu();
        break;
    case hMark:
        // Alt-click on the mark: a test entry, to try the error log and its export (Alt-Shift-click: a serious one).
        // 2026-12-14, PR 1: without it the log and its menu could only be tried after a real error. Hidden on the
        // mark so it is never clicked by accident.
        if (e.mods.isAltDown() && e.mods.isShiftDown())
            bn::logError(bn::LogKind::bug, "test", "a serious test entry (Alt-Shift-click on the dmajorsound mark)");
        else if (e.mods.isAltDown())
            bn::logError(bn::LogKind::error, "test", "a test entry (Alt-click on the dmajorsound mark)");
        break;
    case hPower:
        proc.set(bn::pFreeze, proc.get(bn::pFreeze) >= 0.5 ? 0 : 1);
        break;
    case hTheme:
        // in the dark room the moon leads back to the standard look (the dark room is always dark)
        if (proc.get(bn::pLook) >= 1.5)
            proc.set(bn::pLook, 0);
        else
            proc.set(bn::pTheme, th.dark ? 1 : 0);
        break;
    case hResetPlugin:
        // every setting back to its default, except theme, look and page (2026-12-16: the look is the room's, like
        // the theme; a reset in the dark room should not light up the screen)
        for (const auto& info : bn::kParams)
            if (info.number != bn::pTheme && info.number != bn::pView && info.number != bn::pLook)
                proc.set(info.number, info.def);
        clear();
        refOn = false;
        an.resetLoudness = true;
        break;
    case hBandsArea:
    case hTotal:
        clear();
        break;
    // ---- page tabs
    case hTabCorr:
        proc.set(bn::pView, 0);
        break;
    case hTabMono:
        proc.set(bn::pView, 1);
        break;
    case hTabGonio:
        proc.set(bn::pView, 2);
        break;
    case hTabLoud:
        proc.set(bn::pView, 3);
        break;
    case hRange: {
        const double r = proc.get(bn::pRange);
        proc.set(bn::pRange, r >= 1.5 ? 0 : std::floor(r + 0.5) + 1);
        break;
    }
    case hReference:
        // capture the bands as a reference curve, or drop it
        if (refOn)
            refOn = false;
        else {
            for (int i = 0; i < an.bands; i++) {
                refCorr[(size_t)i] = an.corr[(size_t)i];
                refMono[(size_t)i] = an.monoLoss[(size_t)i];
                refValid[(size_t)i] = an.hasSignal[(size_t)i];
            }
            refBands = an.bands;
            refSetup = an.setupCount;
            refOn = true;
        }
        break;
    // ---- drop-down lists open on a click
    case hMeasure:
        listOpen = 2;
        break;
    case hSpan:
        listOpen = 1;
        break;
    case hTarget:
        listOpen = 3;
        break;
    // ---- loudness page, 2026-12-16: the spec check switch and the report menu
    case hShowSpec:
        proc.set(bn::pShowSpec, proc.get(bn::pShowSpec) >= 0.5 ? 0 : 1);
        break;
    case hReport:
        reportMenu();
        break;
    case hTimecode:
        listOpen = 4;
        break;
    case hDownmix:
        listOpen = 5;
        break;
    case hMeterOrder:
        listOpen = 6;
        break;
    case hColors:
        proc.set(bn::pColors, proc.get(bn::pColors) >= 0.5 ? 0 : 1);
        break;
    // ---- the manual downmix gains: drag like a knob, double-click for the default
    case hDmxCentre:
    case hDmxSurround:
    case hDmxLfe: {
        const int number = id == hDmxCentre ? bn::pDmxCentre : id == hDmxSurround ? bn::pDmxSurround : bn::pDmxLfe;
        auto* p = proc.param(number);
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (now - lastClickTime < 0.35 && lastClickId == id) {  // double-click: back to the default
            proc.set(number, id == hDmxLfe ? -40 : -3);
            lastClickId = 0;
            break;
        }
        lastClickId = id;
        lastClickTime = now;
        p->beginChangeGesture();
        dragId = id;
        dragY = e.position.y;
        dragValue = p->convertTo0to1((float)proc.get(number));
        break;
    }
    // ---- loudness page
    case hLoudReset:
        an.resetLoudness = true;  // a new loudness measurement
        break;
    case hShowGraph:
        proc.set(bn::pShowGraph, proc.get(bn::pShowGraph) >= 0.5 ? 0 : 1);
        break;
    case hShowMeters:
        proc.set(bn::pShowMeters, proc.get(bn::pShowMeters) >= 0.5 ? 0 : 1);
        break;
    case hLoudScale: {  // double-click: the standard zoom
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (now - lastClickTime < 0.35 && lastClickId == id) {
            proc.set(bn::pLoudZoom, 3);
            lastClickId = 0;
        } else {
            lastClickId = id;
            lastClickTime = now;
        }
        break;
    }
    default:
        break;
    }
    repaint();
}

// Dragging a knob or a downmix field: up raises, down lowers; with Shift ten times finer.
void BinocularEditor::mouseDrag(const juce::MouseEvent& e) {
    mousePos = e.position;
    if (!dragId)
        return;
    dragValue += (dragY - e.position.y) / (160 * usc) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    dragValue = juce::jlimit(0.0, 1.0, dragValue);
    dragY = e.position.y;

    // a downmix gain field: in half-dB steps
    if (dragId >= hDmxCentre && dragId <= hDmxLfe) {
        auto* p = proc.param(dragId == hDmxCentre     ? bn::pDmxCentre
                             : dragId == hDmxSurround ? bn::pDmxSurround
                                                      : bn::pDmxLfe);
        const auto& r = p->getNormalisableRange();
        const float v = std::round(r.convertFrom0to1((float)dragValue) * 2) / 2;
        p->setValueNotifyingHost(r.convertTo0to1(v));
        return;
    }

    // a knob
    knobSet(dragId, dragValue, false);
}

// the end of a drag closes its gesture (one undo step in the host)
void BinocularEditor::mouseUp(const juce::MouseEvent& e) {
    mousePos = e.position;
    if (dragId)
        proc.param(dragId == hBands         ? bn::pBands
                   : dragId == hSelectivity ? bn::pSelectivity
                   : dragId == hAveraging   ? bn::pAveraging
                   : dragId == hDmxCentre   ? bn::pDmxCentre
                   : dragId == hDmxSurround ? bn::pDmxSurround
                                            : bn::pDmxLfe)
            ->endChangeGesture();
    dragId = 0;
}

// The mouse wheel: over the loudness graph or its scale it zooms (Shift: the time span); over the bands and averaging
// knobs it turns them (Alt on bands: selectivity; Shift: finer).
void BinocularEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    const int id = hitAt(e.position);
    const double step = (w.deltaY * (w.isReversed ? -1 : 1)) > 0 ? 1 : -1;  // one notch up (+1) or down (-1)

    // Shift-wheel over the graph: the time span
    if (id == hHistory && e.mods.isShiftDown()) {
        proc.set(bn::pSpan, juce::jlimit(0.0, 6.0, std::floor(proc.get(bn::pSpan) + 0.5) - step));
        return;
    }

    // wheel over the graph or its scale: zoom
    if (id == hHistory || id == hLoudScale) {
        proc.set(bn::pLoudZoom, juce::jlimit(0.0, 4.0, std::floor(proc.get(bn::pLoudZoom) + 0.5) - step));
        return;
    }

    // wheel over a knob: turn it
    if (id != hBands && id != hAveraging)
        return;
    const int k = (id == hBands && e.mods.isAltDown()) ? (int)hSelectivity : id;
    knobSet(k, knobFraction(k) + step * (k == hBands ? 1.0 / 9 : e.mods.isShiftDown() ? 0.005 : 0.03), true);
}

// Keys. Escape closes an open list, then the help or the settings panel. Plain letters and digits:
//   R  a new measurement (loudness reset, held lows cleared)     P  pause / go on (the power button)
//   C  show / hide the controls     S  the settings     1 .. 4  the pages
// Every other key, and every key with Cmd, Ctrl or Alt, goes on to the host.
// Why these keys (2026-12-16, Bernd's wish "reset and pause by key"): one key each, the first letter of what it does.
// Rejected: the space bar (it is the DAW's play key; Binocular must never take it) and keys with Cmd / Ctrl (those
// are the DAW's shortcuts: save, undo). The keys only reach Binocular while its window has the keyboard focus (after a
// click into it); then the DAW gets the rest as before.
bool BinocularEditor::keyPressed(const juce::KeyPress& k) {
    if (k == juce::KeyPress::escapeKey) {
        if (listOpen)
            listOpen = 0;
        else if (helpOpen)
            helpOpen = false;
        else if (settingsOpen)
            settingsOpen = false;
        else
            return false;
        repaint();
        return true;
    }
    const auto mods = k.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false;
    const juce::juce_wchar ch = juce::CharacterFunctions::toLowerCase(k.getTextCharacter());
    switch (ch) {
    case 'r':
        an.resetLoudness = true;
        an.clearLows = true;
        break;
    case 'p':
        proc.set(bn::pFreeze, proc.get(bn::pFreeze) >= 0.5 ? 0 : 1);
        break;
    case 'c':
        proc.set(bn::pControls, controlsShown() ? 1 : 0);
        break;
    case 's':
        settingsOpen = !settingsOpen;
        helpOpen = false;
        break;
    case '1':
    case '2':
    case '3':
    case '4':
        proc.set(bn::pView, ch - '1');
        break;
    default:
        return false;
    }
    repaint();
    return true;
}

// ---- the update note

// A click on the update note: download and install (or install what is already there, or try again). Without an
// installer for this system it opens the release page instead.
void BinocularEditor::updateClick() {
    if (bn::updateNewerVersion() <= 0)
        return;
    std::string path;
    const int dl = bn::updateDownloadState(nullptr, &path, nullptr);
    if (bn::updateAssetUrl().empty())
        bn::openWebPage(bn::updateUrl());
    else if (dl == 2)
        bn::openInstaller(path);
    else if (dl != 1)
        bn::updateDownloadStart(true);
}

// a right-click: download and install, download only, where to, what's new
void BinocularEditor::updateMenu() {
    if (bn::updateNewerVersion() <= 0)
        return;
    std::string path;
    const int dl = bn::updateDownloadState(nullptr, &path, nullptr);
    const bool direct = !bn::updateAssetUrl().empty();
    const String dir(bn::updateFolder());
    const String shortDir = juce::File(dir).getFileName().isNotEmpty() ? juce::File(dir).getFileName() : dir;

    // the entries: once downloaded, install or show the file; otherwise the two ways to download
    juce::PopupMenu m;
    if (dl == 2) {
        m.addItem(3, "Install now");
#if JUCE_MAC
        m.addItem(4, "Show in Finder");
#else
        m.addItem(4, "Show in Explorer");
#endif
    } else {
        m.addItem(1, "Download and install", direct && dl != 1);
        m.addItem(2, "Download only (install later)", direct && dl != 1);
    }
    m.addSeparator();
    m.addItem(5, "Download to: " + shortDir + String::fromUTF8(" \xe2\x80\xa6"), dl != 1);
    m.addItem(6, "What's new (release page)");

    // the answer arrives later; the window may be closed by then, hence the SafePointer
    juce::Component::SafePointer<BinocularEditor> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [safe, path, dir](int cmd) {
        if (cmd == 1 || cmd == 2)
            bn::updateDownloadStart(cmd == 1);
        else if (cmd == 3)
            bn::openInstaller(path);
        else if (cmd == 4)
            bn::revealInFileBrowser(path);
        else if (cmd == 6)
            bn::openWebPage(bn::updateUrl());
        else if (cmd == 5 && safe != nullptr) {
            safe->chooser = std::make_unique<juce::FileChooser>("Binocular: choose where updates are downloaded to",
                                                                juce::File(dir));
            safe->chooser->launchAsync(juce::FileBrowserComponent::openMode |
                                           juce::FileBrowserComponent::canSelectDirectories,
                                       [](const juce::FileChooser& fc) {
                                           const juce::File f = fc.getResult();
                                           if (f.isDirectory())
                                               bn::setUpdateFolder(f.getFullPathName().toStdString(), true);
                                       });
        }
    });
}

// ---- the error log

// The error log's menu. Opening it counts as having seen the entries: the dot stops blinking.
void BinocularEditor::logMenu() {
    const int count = bn::logCount();
    bn::logMarkSeen();
    juce::PopupMenu m;
    m.addSectionHeader("Error log: " + String(count) + (count == 1 ? " entry" : " entries"));
    m.addItem(1, "Export log as a file" + String::fromUTF8(" \xe2\x80\xa6"));
    m.addItem(2, "Send to support (" + String(bn::kSupportAddress) + ")" + String::fromUTF8(" \xe2\x80\xa6"));
    m.addSeparator();
    m.addItem(3, "Clear the log", count > 0);

    juce::Component::SafePointer<BinocularEditor> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [safe](int cmd) {
        if (safe == nullptr)
            return;
        if (cmd == 1) {
            const juce::File start =
                juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
                    .getChildFile("Binocular-errors-" + juce::Time::getCurrentTime().formatted("%Y-%m-%d") + ".txt");
            safe->chooser = std::make_unique<juce::FileChooser>("Binocular: export the error log", start, "*.txt");
            const std::string format = safe->formatName();
            const std::string host = juce::PluginHostType().getHostDescription();
            safe->chooser->launchAsync(
                juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                [format, host](const juce::FileChooser& fc) {
                    const juce::File f = fc.getResult();
                    if (f == juce::File())
                        return;
                    if (!bn::logExport(f.getFullPathName().toStdString(), format, host))
                        juce::NativeMessageBox::showForOptionsAsync(
                            juce::MessageBoxOptions::makeOptionsOk(juce::MessageBoxIconType::WarningIcon, "Binocular",
                                                                   "The error log could not be saved to " +
                                                                       f.getFullPathName() + "."),
                            [](int) {});
                });
        } else if (cmd == 2)
            safe->logSendSupport();
        else if (cmd == 3)
            bn::logClear();
    });
}

// "Send to support": the log is saved to the desktop and shown in the Finder / Explorer, then the mail program opens
// a mail to support@dmajorsound.com that asks to attach it. Nothing is sent until the user sends that mail.
// Why to the desktop (2026-12-14, PR 1): the mail program needs the file attached by hand, and the desktop is where a
// user finds it again; the file window shows it right away. Documents is the fallback when there is no desktop.
void BinocularEditor::logSendSupport() {
    juce::File dir = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);
    if (!dir.isDirectory())
        dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    const juce::File f =
        dir.getNonexistentChildFile("Binocular-errors-" + juce::Time::getCurrentTime().formatted("%Y-%m-%d"), ".txt");
    const std::string format = formatName(), host = juce::PluginHostType().getHostDescription();
    if (!bn::logExport(f.getFullPathName().toStdString(), format, host)) {
        juce::NativeMessageBox::showForOptionsAsync(
            juce::MessageBoxOptions::makeOptionsOk(juce::MessageBoxIconType::WarningIcon, "Binocular",
                                                   "The error log could not be saved to " + f.getFullPathName() + "."),
            [](int) {});
        return;
    }
    bn::revealInFileBrowser(f.getFullPathName().toStdString());
    const String link(bn::logMailLink(f.getFileName().toStdString(), format, host));
    juce::Process::openDocument(link, {});
}
