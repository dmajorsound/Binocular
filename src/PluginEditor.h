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
//
//  One class, several files, each for one part of the window (2026-12-23, Bernd's wish for clean, structured code;
//  before, PluginEditor.cpp held nearly all of it in 3300 lines):
//    PluginEditor.cpp      the window itself: size, frame clock, the order of drawing, hit testing
//    EditorHeader.cpp      header and readings strip
//    EditorBands.cpp       correlation and mono loss, the downmix row
//    EditorScopes.cpp      goniometer and vectorscope
//    EditorLoudness.cpp    the loudness page: bar, numbers, history graph, meters
//    EditorSpecCheck.cpp   its spec check            EditorWholeMix.cpp  its whole-mix graph with the outliers
//    EditorReport.cpp      its Report button
//    EditorControls.cpp    the total bar and the controls under the display
//    EditorWidgets.cpp     buttons, knobs, drop-down lists
//    EditorPanels.cpp      help and settings         EditorFooter.cpp    version, error log and update note
//    EditorStatus.cpp      the status line           EditorInput.cpp     mouse and keys
//  What does not need the window has classes of its own: Verdict, PeakMeter, ReferenceCurve, AfterglowTrace, WholeMix.
//  Rejected: a juce::Component for every part. The parts share one scale, one theme and one frame, and the layout moves
//  between them (folded controls, larger windows); as components they would mostly pass those things around.
// =====================================================================================================================

#pragma once

#include "PluginProcessor.h"
#include "AfterglowTrace.h"
#include "Look.h"
#include "PeakMeter.h"
#include "ReferenceCurve.h"
#include "Report.h"
#include "ShownLoudness.h"
#include "Speakers.h"
#include "SpecCheck.h"
#include "Verdict.h"
#include "WholeMix.h"

#include <optional>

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

    int hitAt(juce::Point<float> p) const;  // the id under the pointer (the last registered wins)

    void addHit(int id, float x, float y, float w, float h) { hits.push_back({id, {x, y, w, h}, false}); }

    void addHitCircle(int id, float cx, float cy, float r) {
        hits.push_back({id, {cx - r, cy - r, 2 * r, 2 * r}, true});
    }

    // the pages, in the order of the parameter "View"
    enum class Page {
        correlation,
        monoLoss,
        goniometer,  // on a 5.1 or 7.1 track: the vectorscope
        loudness
    };

    // the drop-down lists
    enum class List {
        none,
        span,
        measure,
        target,
        timecode,
        downmix,
        meterOrder
    };

    // ---- what the window reads from the settings
    Page page() const { return (Page)proc.choice(bn::pView); }

    void showPage(Page p) { proc.set(bn::pView, (int)p); }

    const bn::Target& target() const { return bn::targetAt(proc.get(bn::pTarget)); }

    int frameRate() const { return juce::jlimit(0, 5, proc.choice(bn::pFps)); }

    int startHour() const { return juce::jlimit(0, 2, proc.choice(bn::pTcStart)); }

    bool controlsShown() const { return !proc.isOn(bn::pControls); }

    // the meter stands still: switched off (power button), or held by "On DAW stop: Hold the picture"
    bool paused() const { return proc.isOn(bn::pFreeze) || proc.transportHold.load(); }

    bool measuringNow() const { return an.measuring && !paused(); }

    // the names of the choices, as the boxes and their lists show them
    static constexpr const char* kSpanNames[7] = {"1 min", "5 min", "15 min", "30 min", "1 h", "2 h", "5 h"};
    static constexpr const char* kMeasureNames[3] = {"Always", "Playback", "Timecode"};
    static constexpr const char* kFpsNames[6] = {"23.976", "24", "25", "29.97 DF", "29.97", "30"};
    static constexpr const char* kDownmixNames[3] = {"ITU-R BS.775", "Modern", "Manual"};

    // ---- one frame (PluginEditor.cpp)
    void timerCallback() override;       // about 60 times per second: update note, error log, repaint
    void paintFrame(juce::Graphics& g);  // the drawing itself
    void layOut();                       // the scale, and where the parts sit
    void findHover();                    // what the pointer is over
    void drawPage(bn::Canvas& c);

    float ux(float v) const { return ox + v * usc; }  // units to pixels, across and down

    float uy(float v) const { return v * usc; }

    float fullWidth() const { return (648 + wx) * usc; }  // of the strip, the display and the controls

    // ---- header and strip (EditorHeader.cpp)
    void drawHeader(bn::Canvas& c);
    void drawPower(bn::Canvas& c);
    void drawName(bn::Canvas& c);
    void drawTabs(bn::Canvas& c);
    void drawFormatTag(bn::Canvas& c);
    void drawHeaderButtons(bn::Canvas& c);
    void roundButton(bn::Canvas& c, int id, float cx, float cy, bool open);
    void drawStrip(bn::Canvas& c);
    float drawStripNumbers(bn::Canvas& c);
    float largeReading(bn::Canvas& c, float x, float cy, const juce::String& value, const char* unit);
    float drawPausedTag(bn::Canvas& c);
    float drawVerdict(bn::Canvas& c, float taken);
    void drawSpecLight(bn::Canvas& c, float right);
    juce::uint32 lightColour(bn::Light l) const;

    // ---- correlation and mono loss (EditorBands.cpp)
    struct BandPlot;

    // what one bar shows
    struct BandValue {
        double value, held, level, corr;
    };

    void drawBands(bn::Canvas& c);
    void drawBandScales(bn::Canvas& c, const BandPlot& p);
    void drawHoveredBand(bn::Canvas& c, const BandPlot& p);
    void drawBandBar(bn::Canvas& c, const BandPlot& p, float x, float w, float radius, const BandValue& b);
    void drawBandBars(bn::Canvas& c, const BandPlot& p);
    void drawBandColumns(bn::Canvas& c, const BandPlot& p);
    void drawReference(bn::Canvas& c, const BandPlot& p);
    bool downmixShown() const;
    void drawDownmix(bn::Canvas& c, float x, float y);
    void drawDownmixGains(bn::Canvas& c, float x, float y, float h);

    // ---- goniometer and vectorscope (EditorScopes.cpp)
    static constexpr float kGaugeWidth = 150;  // units

    // a reading beside the scope: a value and a bar
    struct Gauge {
        int id;
        const char* label;
        juce::String value;
        double position;           // of the bar
        const char *left, *right;  // the words at its ends
    };

    void drawGoniometer(bn::Canvas& c);
    void drawStereoGauges(bn::Canvas& c, float y);
    void drawVectorscope(bn::Canvas& c);
    void followSpeakerLevels(const bn::SpeakerSet& speakers);
    void drawSpeakerShape(bn::Canvas& c, const bn::SpeakerSet& speakers, float cx, float cy, float r);
    void drawSpeakers(bn::Canvas& c, const bn::SpeakerSet& speakers, float cx, float cy, float r);
    void drawRoomGauges(bn::Canvas& c, float y);
    static void drawTrace(bn::Canvas& c, bn::AfterglowTrace& trace, float cx, float cy);
    float gaugeX(int side) const;
    template <class FillBar>
    void drawGauge(bn::Canvas& c, float x, float y, const Gauge& g, FillBar fillBar);
    void drawBalanceGauge(bn::Canvas& c, float x, float y, const Gauge& g);
    void drawLevelGauge(bn::Canvas& c, float x, float y, const Gauge& g, float mark, float range);

    // ---- the loudness page (EditorLoudness.cpp, EditorSpecCheck.cpp, EditorWholeMix.cpp)
    struct MeterLayout;

    // the loudness scale of the graph and the loudness meters
    struct LoudnessScale {
        float top, bottom;             // pixels
        double lowest, highest, step;  // LUFS (cinema: dB Leq(m)), and LU or dB between the lines
        double target, tolerance;      // cinema: the limit, without a tolerance

        float height() const { return bottom - top; }

        float y(double level) const {
            return bottom - height() * (float)juce::jlimit(0.0, 1.0, (level - lowest) / (highest - lowest));
        }

        bool shows(double level) const { return level > lowest && level < highest; }
    };

    void drawLoudness(bn::Canvas& c);
    void drawLoudnessBar(bn::Canvas& c, float left, float right);
    void drawDeliveryNumbers(bn::Canvas& c, float left, float right, float top);
    LoudnessScale loudnessScale(float top, float bottom) const;
    void drawLoudnessScale(bn::Canvas& c, const LoudnessScale& s, float x, float gridWidth);
    void drawTargetLine(bn::Canvas& c, const LoudnessScale& s, float x, float w);
    void drawGraphGround(bn::Canvas& c, const LoudnessScale& s, float x, float w);
    void drawLoudnessCurve(bn::Canvas& c, const LoudnessScale& s, float x, float w, const std::vector<double>& levels);
    juce::uint32 loudnessColour(double level) const;
    void drawHistory(bn::Canvas& c, const LoudnessScale& s, float x, float w);
    void drawCrosshair(bn::Canvas& c, const LoudnessScale& s, float x, float w, float at, float boxTop,
                       const juce::String& when, double level);
    void drawLoudnessMeters(bn::Canvas& c, const LoudnessScale& s, const MeterLayout& m);
    void drawPeakMeters(bn::Canvas& c, const LoudnessScale& s, const MeterLayout& m);
    void drawLoudnessLine(bn::Canvas& c, float left, float right);

    void drawSpecCheck(bn::Canvas& c, float x, float y, float w, float h);
    void drawSpecRow(bn::Canvas& c, int id, const bn::CheckRow& row, float x, float y, float w, float h);

    void drawWholeMix(bn::Canvas& c, const LoudnessScale& s, float x, float w);
    void drawOutliers(bn::Canvas& c, const LoudnessScale& s, float x, float w);
    juce::String slotText(long long slot) const;
    juce::String outlierText(const bn::Outlier& o) const;

    // ---- the loudness report (EditorReport.cpp); the numbers are the entries of its menu
    enum class ReportFile {
        pdf = 1,
        values,
        timeline
    };
    void reportMenu();
    void saveReport(ReportFile kind);
    bn::ReportInfo reportInfo() const;

    // ---- total bar and controls (EditorControls.cpp)
    void drawTotal(bn::Canvas& c);
    void drawControls(bn::Canvas& c);
    void drawFoldedControls(bn::Canvas& c, float y, float h);
    void drawOpenControls(bn::Canvas& c);
    void drawOffset(bn::Canvas& c, float x, float labelY, float noteY);
    void drawPolarityWarning(bn::Canvas& c, float x, float cy, float w);
    double offsetMs() const;
    void controlsToggle(bn::Canvas& c, float cx, float cy);
    static int draggedParameter(int id);
    bool selectivityActive() const;
    double knobFraction(int id) const;
    static double knobValue(int id, double f);

    // ---- controls drawn the same way everywhere (EditorWidgets.cpp)
    void button(bn::Canvas& c, int id, float x, float y, float w, float h, bool on, const juce::String& text);
    void segmented(bn::Canvas& c, int firstId, float x, float y, std::initializer_list<const char*> labels, int on,
                   int disabled);
    void meterTrack(bn::Canvas& c, float x, float y, float w, float h, float r);
    void knob(bn::Canvas& c, int id, float cx, double f, const juce::String& label, const juce::String& value);
    void dropdown(bn::Canvas& c, List list, int id, float x, float y, float w, float h, const juce::String& text,
                  const juce::Font& f);

    struct ListEntry {
        juce::String text;
        bool title;  // a group title (not clickable), e.g. "Broadcast"
        bool on;     // the current choice
    };

    static List listOf(int id);
    bool listFits(List list) const;
    std::vector<ListEntry> listEntries(List list) const;
    void drawList(bn::Canvas& c);
    void listPick(int k);

    // the box a list belongs to, where it was drawn last
    juce::Rectangle<float>& listBox(List list) { return listBoxes[(size_t)list]; }

    // ---- help and settings (EditorPanels.cpp)
    juce::Rectangle<float> drawPanel(bn::Canvas& c, int id, int closeId, const char* title, float height);
    void drawHelp(bn::Canvas& c);
    void drawSettings(bn::Canvas& c);
    bool sizeFits(int k) const;
    void chooseSize(int k);

    // ---- footer (EditorFooter.cpp)
    void drawFooter(bn::Canvas& c);
    void drawMark(bn::Canvas& c, juce::Rectangle<float> area);
    void noteDot(bn::Canvas& c, float cx, float cy, bool full);
    juce::uint32 noteTextColour() const;
    float drawLogNote(bn::Canvas& c, float x, float y);
    void drawUpdateNote(bn::Canvas& c, float right, float y);
    void updateClick();
    void updateMenu();
    void chooseUpdateFolder(const juce::File& current);
    void logMenu();
    void logExportFile();
    void logSendSupport();
    static bool writeLog(const juce::File& file, const std::string& format);

    // ---- status line (EditorStatus.cpp): the sentence for an id, empty if it belongs to another part
    void drawStatus(bn::Canvas& c);
    bool showsPolarityWarning() const;
    juce::String idleText() const;
    juce::String headerHelp(int id) const;
    juce::String stripHelp(int id) const;
    juce::String bandsHelp(int id) const;
    juce::String hoveredBandText() const;
    juce::String scopesHelp(int id) const;
    juce::String controlsHelp(int id) const;
    juce::String listHelp(int id) const;
    juce::String loudnessBarHelp(int id) const;
    juce::String loudnessHelp(int id) const;
    juce::String settingsHelp(int id) const;
    juce::String footerHelp(int id) const;
    juce::String updateHelp() const;

    // ---- mouse and keys (EditorInput.cpp)
    void clickOpenList(int id);
    bool clickSetting(int id);
    bool clickKnob(int id, const juce::MouseEvent& e);
    void clickAction(int id, juce::ModifierKeys mods);
    bool isDoubleClick(int id);
    void toggleSettings();
    bool closeTopmost();
    void resetPlugin();

    // ---- helpers for files and messages (PluginEditor.cpp)
    void checkReadings();  // a reading that is not a number is a bug: noted in the error log (once per window)
    std::string formatName() const;  // VST3, AU, CLAP ... for the log
    static std::string hostName();   // the DAW, for the log and the report
    static juce::File desktopFolder();
    static void showProblem(const juce::String& text);

    // ================================================ state ==========================================================

    BinocularProcessor& proc;
    bn::Analyzer& an;
    bn::Theme th;
    bn::Fonts fonts;
    bn::TextWidths textWidths;
    std::unique_ptr<juce::FileChooser> chooser;  // the open file dialog (it must outlive its launch)

    // ---- layout of this frame (units -> pixels)
    float usc = 1, ox = 0, wx = 0, ex = 0;

    // Where the parts sit, in units (they include ex). 2026-12-16: the readings strip takes the top of the window under
    // the header, and the controls can be folded away; so the display no longer has one fixed place, and every page
    // draws itself inside dTop .. dTop + dH. cTop / cH: the controls box, totalY: the total correlation bar.
    static constexpr float dTop = 104;
    float dH = 234, cTop = 366, cH = 104, totalY = 347;

    // ---- pointer
    std::vector<HitArea> hits, lastHits;  // the areas of this frame while it is drawn, and of the last whole frame
    juce::Point<float> mousePos{-1000, -1000};
    int hover = 0;
    bool altDown = false;
    int hoverBand = -1;  // the band under the pointer
    int dragId = 0;
    float dragY = 0;
    double dragValue = 0;
    int lastClickId = 0;  // for double-clicks
    double lastClickTime = 0;

    // ---- what is open
    bool helpOpen = false, settingsOpen = false;
    List listOpen = List::none;
    std::array<juce::Rectangle<float>, 7> listBoxes;  // one per List

    // ---- judged once per frame, for every part that shows it
    bn::ShownLoudness shown{};  // the loudness readings in the measure of the target
    bn::Verdict verdict;
    bn::SpecResult spec;

    // ---- pages
    bn::ReferenceCurve reference;

    struct {
        bn::AfterglowTrace trace;
        int read = 0;     // how far the analyzer's ring is drawn
        double peak = 0;  // for the automatic gain
    } gonio;

    struct {
        bn::AfterglowTrace trace;
        int read = 0;
        double topDb = -120;  // the loudest speaker, for the shape's scale
        std::array<double, bn::ScopeReadings::kMaxCh> levelDb = [] {
            std::array<double, bn::ScopeReadings::kMaxCh> silent;
            silent.fill(-120);
            return silent;
        }();
        std::optional<juce::Point<double>> mean;  // where the sound sat last
    } vector;

    std::array<bn::PeakMeter, bn::LoudnessReadings::kMaxCh> peakMeters;
    std::vector<double> curve;  // the history graph's values (kept, so no frame allocates)
    bn::WholeMix wholeMix;

    // ---- time and one-time notes
    double lastFrame = 0, frameDt = 1.0 / 60;  // ms counter; seconds since the last frame
    bool sizeReady = false;                    // the size is set: from now on resized() remembers it
    bool readingBad = false, paintFailed = false;
    int lastSevere = 0;     // serious problems not yet seen, last frame
    double blinkUntil = 0;  // the log note blinks until then (ms counter)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BinocularEditor)
};
