// =====================================================================================================================
//  Binocular - EditorPanels.cpp
//
//  The two panels that open over the strip and the display: help ("?" in the header) and settings (the gear).
// =====================================================================================================================

#include "PluginEditor.h"

using bn::Canvas;
using bn::Theme;

// The window size presets (Settings, Window size): 0.75, 1, 1.5 and 2 times the 680 x 520 base, so every text and
// line keeps its proportions exactly. XL added 2026-12-18 (Bernd: "better scalability"; the idea of S / M / L / XL
// sizes was in the concept notes since 2026-12-10): for a large screen at the mixing position or a 4K monitor.
static constexpr struct {
    int width, height;
} kSizes[4] = {{510, 390}, {680, 520}, {1020, 780}, {1360, 1040}};

// The panel itself: in the middle of the strip and the display (2026-12-16: the display alone became too short for it
// on the band pages), with a title and an x to close it. Returns its area.
juce::Rectangle<float> BinocularEditor::drawPanel(Canvas& c, int id, int closeId, const char* title, float height) {
    const float roomW = fullWidth(), roomH = (418 + ex) * usc;
    const float w = juce::jmin(560 * usc, roomW - 24 * usc), h = juce::jmin(height * usc, roomH - 16 * usc);
    const float x = ux(16) + (roomW - w) / 2, y = uy(52) + (roomH - h) / 2;
    addHit(id, x, y, w, h);
    c.card(x, y, w, h, 10 * usc, th.panel2, th.line);
    c.colour(th.text);
    c.textL(fonts.helpTitle, title, x + 20 * usc, y + 26 * usc);

    // close (x), top right of the panel
    const float x1 = x + w - 27 * usc, x2 = x + w - 15 * usc, y1 = y + 19 * usc, y2 = y + 31 * usc;
    addHit(closeId, x + w - 34 * usc, y + 12 * usc, 26 * usc, 26 * usc);
    c.colour(hover == closeId ? th.text : th.muted);
    c.line(x1, y1, x2, y2, 1.4f * usc);
    c.line(x2, y1, x1, y2, 1.4f * usc);
    return {x, y, w, h};
}

// The help panel: a short guide and "Read Manual".
void BinocularEditor::drawHelp(Canvas& c) {
    const auto panel = drawPanel(c, hHelpPanel, hHelpClose, "Binocular - Help", 282);
    const float x = panel.getX() + 20 * usc;

    // each line with the distance to the next one
    static constexpr struct {
        const char* text;
        float next;
    } lines[] = {
        {"Correlation: how left and right relate in each band. +1 in phase, 0 unrelated, -1 out of phase.", 22},
        {"Mono loss: how many dB each band drops when the sides are summed to mono.", 22},
        {"Goniometer: the stereo image as a trace, the correlation of the full signal below.", 22},
        {"Loudness: momentary, short-term, integrated, range and true peak against a target. The graph", 16},
        {"shows the history, as much time as set top left. Timecode measures by the DAW position.", 22},
        {"On a 5.1 or 7.1 track Binocular switches by itself and measures all the channels.", 22},
        {"Keys: R new measurement, P pause, C controls, S settings, 1 to 4 the pages, Esc closes.", 22},
    };

    float y = panel.getY() + 56 * usc;
    c.colour(th.text);
    for (const auto& line : lines) {
        c.textL(fonts.small, line.text, x, y);
        y += line.next * usc;
    }
    c.colour(th.muted);
    c.textL(fonts.small, "Move the mouse over any control: its explanation shows at the bottom left.", x, y);

    // the manual
    const float w = 120 * usc, h = 24 * usc;
    const float buttonX = panel.getRight() - w - 20 * usc, buttonY = panel.getBottom() - h - 16 * usc;
    addHit(hManual, buttonX, buttonY, w, h);
    c.colour(hover == hManual ? Theme::mix(th.accent, 0xFFFFFF, 0.25) : th.accent);
    c.box(buttonX, buttonY, w, h, h / 2);
    c.colour(th.accentText);
    c.textC(fonts.tabOn, "Read Manual", buttonX + w / 2, buttonY + h / 2);

    // colors, size and look: in the settings (the gear); 2026-12-16 the colors button moved there from here
    c.colour(th.muted);
    c.textL(fonts.small, "Window size, look, colors and the DAW transport: the gear in the header.", x,
            buttonY + h / 2);
}

// The settings panel: window size, look, colors, what happens when the DAW stops and plays, the loudness bars.
// 2026-12-16 (Bernd's wishes: scalable window for mixer screens and laptops, high contrast and dark room, coupling to
// the DAW transport, a calm main view): these are set once per room or project, not during the mix, so they sit in
// one panel instead of in the main view.
void BinocularEditor::drawSettings(Canvas& c) {
    // 296 units high since 2026-12-18 (one more row: the loudness bars)
    const auto panel = drawPanel(c, hSettingsPanel, hSettingsClose, "Settings", 296);
    const float labelX = panel.getX() + 20 * usc, x = panel.getX() + 150 * usc;
    float y = panel.getY() + 58 * usc;

    // a row: its label, then the choices as one segmented control
    const auto row = [&](const char* label, int firstId, std::initializer_list<const char*> choices, int on,
                         int disabled = 0) {
        c.colour(th.muted);
        c.textL(fonts.label, label, labelX, y);
        segmented(c, firstId, x, y, choices, on, disabled);
        y += 34 * usc;
    };

    // window size: which preset the window has now (none while dragged to another size); a preset larger than the
    // screen is greyed out (2026-12-18: XL does not fit on a laptop, and a window larger than the screen hides its
    // own corner, so it could not be made smaller again by dragging)
    int current = -1, tooLarge = 0;
    for (int k = 0; k < (int)std::size(kSizes); k++) {
        if (std::abs(getWidth() - kSizes[k].width) <= 2 && std::abs(getHeight() - kSizes[k].height) <= 2)
            current = k;
        if (!sizeFits(k))
            tooLarge |= 1 << k;
    }
    row("Window size", hSize0, {"Small", "Medium", "Large", "XL"}, current, tooLarge);
    row("Look", hLook0, {"Standard", "High contrast", "Dark room"}, proc.choice(bn::pLook));
    row("Colors", hColor0, {"Standard", "Colorblind-safe"}, proc.choice(bn::pColors));
    row("When the DAW stops", hStop0, {"Keep running", "Hold the picture"}, proc.choice(bn::pOnStop));
    row("When the DAW plays", hPlay0, {"Go on", "New measurement"}, proc.choice(bn::pOnPlay));

    // the loudness bars next to the graph: M always, S and I each on or off (2026-12-18, Bernd's wish). Two
    // separate switches rather than one choice, because both may be on or off.
    const float w = 92 * usc, h = 22 * usc;
    c.colour(th.muted);
    c.textL(fonts.label, "Loudness bars", labelX, y);
    button(c, hBarToggleS, x, y - h / 2, w, h, proc.isOn(bn::pMeterS), "Short-term");
    button(c, hBarToggleI, x + w + 8 * usc, y - h / 2, w, h, proc.isOn(bn::pMeterI), "Integrated");
    c.colour(th.dim);
    c.textL(fonts.note, "Momentary is always shown", x + 2 * w + 22 * usc, y);

    // the keys, as a reminder
    c.textL(fonts.note, "Keys: R new measurement   P pause   C controls   S settings   1 to 4 pages   Esc closes",
            labelX, panel.getBottom() - 20 * usc);
}

// Whether window size preset k fits inside the usable area of the screen the window is on (with room for the host's
// title bar). Without a screen (the screenshot tool) every size fits.
bool BinocularEditor::sizeFits(int k) const {
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds());
    if (display == nullptr)
        return true;
    return kSizes[k].width <= display->userBounds.getWidth() &&
           kSizes[k].height + 60 <= display->userBounds.getHeight();
}

// A window size preset. 2026-12-16 (Bernd's wish: "for mixer screens and laptops"): one click instead of dragging the
// corner to a size that fits. Free resizing stays.
void BinocularEditor::chooseSize(int k) {
    setSize(kSizes[k].width, kSizes[k].height);
}
