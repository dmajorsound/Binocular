// =====================================================================================================================
//  Binocular - PluginEditor.h
//
//  Binocular's window, top to bottom: header (name, tabs, settings, help, theme), the readings strip (momentary,
//  short-term, integrated and the verdict, on every page), the display (correlation, mono loss, goniometer or
//  loudness), the total correlation bar, the controls (can be folded away), the status line and the footer.
//
//  How it works:
//    - Everything is drawn by hand in paint(), about 60 times per second (timerCallback), from the analyzer's readings.
//    - The layout is in units of a 680 x 520 window; usc scales units to pixels. Extra width (wx) and height (ex) of a
//      larger window go to the display.
//    - While drawing, every clickable area is registered with a Hit id; the mouse handlers act on that id.
// =====================================================================================================================

#pragma once

#include "PluginProcessor.h"
#include "Look.h"
#include "Report.h"
#include "SpecCheck.h"

class BinocularEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit BinocularEditor(BinocularProcessor&);
    ~BinocularEditor() override;

    void paint(juce::Graphics&) override;  // one frame (paintFrame); an exception there goes to the error log
    void resized() override;

    void mouseMove(const juce::MouseEvent& e) override { mousePos = e.position; }

    void mouseExit(const juce::MouseEvent&) override { mousePos = {-1000, -1000}; }

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override;
    bool keyPressed(const juce::KeyPress& k) override;

    // for tools/screenshots.cpp: opens the help (1) or the settings (2) panel, 0 closes both
    void showOverlayForScreenshot(int which) {
        helpOpen = which == 1;
        settingsOpen = which == 2;
    }

    std::unique_ptr<juce::FileChooser> chooser;  // "Download to:" in the update menu

private:
    // ---- what the mouse can point at
    // Every frame, the drawing code registers the areas it drew (addHit) with one of these ids; the mouse handlers
    // look up the id under the pointer (hitAt) and act on it. The numbers only need to be different.
    enum Hit {
        hNone = 0,

        // knobs and buttons under the display
        hBands = 1,
        hSelectivity = 2,
        hAveraging = 3,
        hHold = 4,
        hReference = 33,
        hOffset = 34,

        // header
        hPower = 10,
        hTheme = 13,
        hResetPlugin = 14,
        hSurroundTag = 18,
        hTabCorr = 30,
        hTabMono = 31,
        hTabGonio = 35,
        hTabLoud = 36,
        hHelp = 41,

        // correlation and mono loss pages
        hBandsArea = 20,
        hTotal = 21,
        hRange = 32,
        hDownmix = 37,
        hDmxCentre = 27,
        hDmxSurround = 28,
        hDmxLfe = 29,

        // goniometer page and 5.1 vectorscope
        hGonio = 22,
        hBalance = 23,
        hWidth = 24,
        hVector = 25,
        hFrontRear = 26,

        // loudness page
        hMeterOrder = 38,
        hShowGraph = 46,
        hLoudScale = 47,
        hShowMeters = 48,
        hTarget = 50,
        hMaxMomentary = 51,
        hMaxShort = 52,
        hTimecode = 53,
        hMeasure = 56,
        hLoudReset = 57,
        hSpan = 58,
        hHistory = 59,
        hReading0 = 80,  // 80 .. 86: momentary, short-term, integrated, dialog, range, true peak, measured time
        hPeaks = 87,

        // footer, help panel and drop-down lists
        hUpdate = 40,
        hLog = 49,   // the error log note, left of the version
        hMark = 60,  // the dmajorsound mark (Alt-click: a test entry in the error log)
        hManual = 42,
        hHelpPanel = 43,
        hHelpClose = 44,
        hColors = 45,
        hList = 69,
        // the entries of an open list: 120 .. 139. They were 70 .. 79; the target list outgrew ten entries
        // (2026-12-16, EBU R128 s1 added) and 80 is taken by the readings, so the block moved up.
        hListItem0 = 120,

        // loudness page, 2026-12-16 (Bernd's wish: spec check, whole-mix history, report)
        // (90 .. 110 are taken by the window rework done at the same time)
        hShowSpec = 112,
        hSpecPanel = 113,
        hReport = 114,
        hSpecRow0 = 115,  // 115 .. 119: the rows of the spec check
        hMarker0 = 160,   // 160 ...: the outlier markers of the whole-mix graph

        // 2026-12-16 (Bernd's wish: GUI and usability)
        hStrip0 = 90,         // 90 .. 92: momentary, short-term, integrated in the readings strip
        hVerdict = 93,        // the verdict at the right of the strip (room for the target traffic light)
        hSettings = 94,       // the gear in the header
        hSettingsPanel = 95,  // the settings panel
        hSettingsClose = 96,  // its x
        // 97 .. 99: the window sizes until 2026-12-18; they moved to 144 .. 147 when XL made them four
        hSize0 = 144,           // 144 .. 147: window size small, medium, large, extra large
        hLook0 = 100,           // 100 .. 102: standard, high contrast, dark room
        hColor0 = 103,          // 103 .. 104: standard, colorblind-safe colors
        hStop0 = 105,           // 105 .. 106: on DAW stop: keep running, hold the picture
        hPlay0 = 107,           // 107 .. 108: on DAW play: go on, new measurement
        hControlsToggle = 109,  // shows or hides the controls
        hPausedTag = 110,       // the "Paused" / "Held" tag in the strip
        hBarI = 111,            // 2026-12-18: the integrated bar (111 was free between the two blocks)
        hSpecLight = 140,       // 2026-12-18: the spec traffic light in the readings strip (after the list block)
        hBarToggleS = 141,      // settings: the short-term bar on / off
        hBarToggleI = 142       // settings: the integrated bar on / off
    };

    static constexpr int kListItems = 20;  // room for 20 entries per list

    // a registered area: a rectangle, or the circle inside it (round = true)
    struct HitArea {
        int id;
        juce::Rectangle<float> r;
        bool round;
    };

    void timerCallback() override;          // about 60 times per second: hover, the update note, repaint
    void paintFrame(juce::Graphics& g);     // the drawing itself
    int hitAt(juce::Point<float> p) const;  // the id under the pointer (the last registered wins)

    void addHit(int id, float x, float y, float w, float h) { hits.push_back({id, {x, y, w, h}, false}); }

    void addHitCircle(int id, float cx, float cy, float r) {
        hits.push_back({id, {cx - r, cy - r, 2 * r, 2 * r}, true});
    }

    // ---- the parts of the window, each drawn by one function
    void drawHeader(bn::Canvas& c);
    void drawStrip(bn::Canvas& c);  // the readings strip: momentary, short-term, integrated, verdict (every page)
    void computeVerdicts();         // the loudness verdict against the target, for the strip and the loudness page
    void drawBands(bn::Canvas& c);
    void drawGoniometer(bn::Canvas& c);
    void drawVectorscope(bn::Canvas& c);
    void drawLoudness(bn::Canvas& c);
    void drawTotal(bn::Canvas& c);
    void drawControls(bn::Canvas& c);
    void drawList(bn::Canvas& c);                            // the open drop-down list, on top of everything
    void listPick(int k);                                    // an entry of the open list was clicked
    bool downmixShown() const;                               // the 5.1 downmix row is on the current page
    void drawDownmix(bn::Canvas& c, float x, float y);       // the 5.1 downmix row: preset and manual gains
    void drawHelp(bn::Canvas& c);                            // the help panel
    void drawSettings(bn::Canvas& c);                        // the settings panel: size, look, colors, transport, keys
    void controlsToggle(bn::Canvas& c, float cx, float cy);  // the small chevron that shows or hides the controls
    // a choice of 2 to 4 as joined buttons; bit k of disabled greys entry k out (it cannot be picked)
    void segmented(bn::Canvas& c, int id0, float x, float y, const char* const* labels, int n, int on,
                   int disabled = 0);
    bool sizeFits(int k) const;  // window size preset k fits on the screen the window is on

    bool controlsShown() const { return proc.get(bn::pControls) < 0.5; }

    // the meter stands still: switched off (power button), or held by "On DAW stop: Hold the picture"
    bool paused() const { return proc.get(bn::pFreeze) >= 0.5 || proc.transportHold.load(); }

    void drawFooter(bn::Canvas& c);  // version, update note, mark
    void drawStatus(bn::Canvas& c);  // the status line: what the pointer is over

    // ---- loudness page: spec check, whole mix, report (2026-12-16, Bernd's wish; in PluginEditorLoudness.cpp, a file
    // of its own so the window's layout work and this feature can change side by side without getting in each
    // other's way)
    void drawSpec(bn::Canvas& c, float x, float y, float w, float h, const bn::Target& tg);  // target against measured
    void drawWholeMix(bn::Canvas& c, float x, float y, float w, float h, double lo, double hi,
                      const bn::Target& tg);    // the whole mix in the graph area, with the outlier markers
    juce::String loudnessStatus(int hv) const;  // the status line for these parts ("" for anything else)
    void reportMenu();                          // the Report button: PDF, CSV, timeline
    void saveReport(int kind);                  // 1 PDF, 2 CSV, 3 timeline CSV: asks where, then writes it
    bn::ReportInfo reportInfo() const;          // mix name, date, version, host ... for the report

    // ---- controls drawn the same way everywhere

    void knob(bn::Canvas& c, int id, float cx, float cy, float r, double f, const juce::String& label,
              const juce::String& value);
    void button(bn::Canvas& c, float x, float y, float w, float h, bool on, bool hot, const juce::String& text);
    void dropdown(bn::Canvas& c, float x, float y, float w, float h, bool hot, const juce::String& text,
                  const juce::Font& f);

    // knobs: 0..1 on their track
    double knobFraction(int id) const;
    void knobSet(int id, double f, bool gesture);
    void knobDefault(int id);

    // ---- the update note in the footer
    void updateClick();  // a click: download, install or open the release page
    void updateMenu();   // its menu: download only, choose the folder, show the release

    // ---- the error log note in the footer
    void logMenu();         // a click: export the log, send it to support, clear it
    void logSendSupport();  // saves the log to the desktop, shows it, and opens a mail to support
    void checkReadings();   // a reading that is not a number is a bug: noted in the error log (once per window)
    std::string formatName() const;  // VST3, AU, CLAP ... for the log
    bool readingBad = false, paintFailed = false;
    int lastSevere = 0;     // serious problems not yet seen, last frame
    double blinkUntil = 0;  // the log note blinks until then (ms counter)

    // ---- state
    BinocularProcessor& proc;
    bn::Analyzer& an;
    bn::Theme th;
    bn::Fonts fonts;

    // layout of the last frame (units -> pixels)
    float usc = 1, ox = 0, wx = 0, ex = 0;

    // Where the parts sit, in units (they include ex). 2026-12-16: the readings strip takes the top of the window under
    // the header, and the controls can be folded away; so the display no longer has one fixed place, and every page
    // draws itself inside dTop .. dTop + dH. cTop / cH: the controls box, totalY: the total correlation bar.
    float dTop = 104, dH = 234, cTop = 366, cH = 104, totalY = 347;

    float ux(float v) const { return ox + v * usc; }

    float uy(float v) const { return v * usc; }

    std::vector<HitArea> hits, lastHits;
    juce::Point<float> mousePos{-1000, -1000};
    int hover = 0;
    bool altDown = false;

    // interaction
    int dragId = 0;
    float dragY = 0;
    double dragValue = 0;
    int lastClickId = 0;
    double lastClickTime = 0;     // for double-clicks
    juce::String verdictText[3];  // the loudness verdict (integrated, true peak, range), shown on hover
    juce::uint32 verdictColour[3]{};
    juce::String verdictHead, verdictShort;  // for the strip: "On target", "+0.3 LU"
    bool useDialogNow = false;
    bn::Light specLight = bn::Light::none;  // the strip's spec lamp, for the status line               // the target
                                            // judges the dialog, and enough dialog was found
    bool helpOpen = false, settingsOpen = false;
    int listOpen = 0;  // 1: history span, 2: measure, 3: target, 4: timecode, 5: downmix, 6: 5.1 meter order
    juce::Rectangle<float> spanBox, measureBox, targetBox, tcBox, downmixBox, orderBox;
    int hoverBand = -1;

    // reference curve (captured from the bands)
    bool refOn = false;
    int refBands = 0, refSetup = -1;
    std::array<double, bn::Analyzer::kMaxBands> refCorr{}, refMono{};
    std::array<bool, bn::Analyzer::kMaxBands> refValid{};

    // goniometer: the trace draws into an image that fades every frame (afterglow)
    juce::Image gonioImage;
    juce::uint32 gonioBg = 0;
    int gonioRead = 0;
    juce::Image vecImage;
    juce::uint32 vecBg = 0;
    int vecRead = 0;
    double shapeTop = -120;  // the loudest speaker, for the shape's scale
    double shapeDb[8] = {-120, -120, -120, -120,
                         -120, -120, -120, -120};  // speaker shape: up at once, down at 24 dB per second
    double lastVecX = std::numeric_limits<double>::quiet_NaN(), lastVecY = 0;
    double gonioPeak = 0;

    // peak meters
    double peakDb[8] = {-120, -120, -120, -120,
                        -120, -120, -120, -120};  // the shown level: falls back 20 dB per second
    double holdDb[8] = {-120, -120, -120, -120, -120, -120, -120, -120};  // the peak hold line: 2 s, then falls back
    double holdTime[8] = {};                          // [8]: up to 7.1 (2026-12-16; before: 6 for 5.1)
    std::array<float, bn::Analyzer::kSteps> stepY{};  // the history graph's points of the last frame

    // spec check and whole mix: what was drawn last (for the status line), and the whole mix, worked out a few
    // times per second rather than every frame (a 5-hour mix has 180000 slots)
    bn::SpecResult lastSpec;
    std::vector<bn::MixColumn> wmCols;
    std::vector<bn::Outlier> wmOut;
    int wmOutTotal = 0;
    long long wmFirst = 0, wmLast = -1;
    double wmTime = -1e9;
    int wmTarget = -1, wmColsWanted = 0;

    // timing and size
    double lastFrame = 0, frameDt = 1.0 / 60;
    bool sizeReady = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BinocularEditor)
};
