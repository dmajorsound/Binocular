// =====================================================================================================================
//  Binocular - EditorHeader.cpp
//
//  The top of the window, the same on every page:
//
//    Header          power, name, format tag, page tabs, settings, help, theme
//    Readings strip  momentary, short-term, integrated, the "Paused" / "Held" tag, the spec light and the verdict
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"

using bn::Canvas;
using juce::String;

namespace {

// the tagline "Mmm…etering!"
String tagline() {
    return "Mmm" + bn::ellipsis() + "etering!";
}

// eight short lines around a center: the teeth of the gear, the rays of the sun
void rays(Canvas& c, float cx, float cy, float inner, float outer, float width, float usc) {
    for (int i = 0; i < 8; i++) {
        const float a = i * 0.7854f;
        c.line(cx + std::sin(a) * inner * usc, cy - std::cos(a) * inner * usc, cx + std::sin(a) * outer * usc,
               cy - std::cos(a) * outer * usc, width * usc);
    }
}

}  // namespace

// =====================================================================================================================
//  Header
// =====================================================================================================================

// Power button, the name and tagline, the format tag (Stereo / 5.1), the page tabs, the theme switch and help.
void BinocularEditor::drawHeader(Canvas& c) {
    drawPower(c);
    drawName(c);
    drawTabs(c);
    drawFormatTag(c);
    drawHeaderButtons(c);
}

// On / off: a round power button. On (blue): the meter runs. Off: it keeps the last picture.
// The audio always passes, either way.
void BinocularEditor::drawPower(Canvas& c) {
    const float x = ux(28), y = uy(26), r = 11 * usc;
    addHitCircle(hPower, x, y, r + 3 * usc);
    c.colour(!proc.isOn(bn::pFreeze) ? th.accent : (hover == hPower ? th.text : th.dim));
    c.ring(x, y, r, 1.6f * usc);
    c.arc(x, y, 6 * usc, 0.55f, 5.73f, 1.6f * usc);
    c.line(x, y - 7.5f * usc, x, y - 1 * usc, 1.6f * usc);
}

// the Binocular mark (two rings, blue and mint like the meter), the name and the tagline
void BinocularEditor::drawName(Canvas& c) {
    c.colour(th.blue);
    c.ring(ux(54), uy(26), 7.5f * usc, 1.8f * usc);
    c.colour(th.mint);
    c.ring(ux(63), uy(26), 7.5f * usc, 1.8f * usc);
    c.colour(th.text);
    c.textL(fonts.title, "Binocular", ux(78), uy(3.9f) + fonts.title.getHeight() / 2);
    c.colour(th.muted);
    c.textL(fonts.body, tagline(), ux(79), uy(26.45f) + fonts.body.getHeight() / 2);
}

// the pages: one segmented control
void BinocularEditor::drawTabs(Canvas& c) {
    c.card(ux(190), uy(12), 294 * usc, 28 * usc, 14 * usc, th.panel, th.line);
    static const char* const names[4] = {"Correlation", "Mono loss", "Goniometer", "Loudness"};
    static constexpr int ids[4] = {hTabCorr, hTabMono, hTabGonio, hTabLoud};
    const float y = uy(15), w = 72 * usc, h = 22 * usc;
    for (int k = 0; k < 4; k++) {
        const float x = ux(193 + k * 72.0f);
        const bool chosen = (int)page() == k, hot = hover == ids[k];
        addHit(ids[k], x, y, w, h);
        if (chosen || hot) {
            c.colour(chosen ? th.accent : th.hover);
            c.box(x, y, w, h, 11 * usc);
        }
        c.colour(chosen ? th.accentText : hot ? th.text : th.muted);
        c.textC(chosen ? fonts.tabOn : fonts.body, names[k], x + 36 * usc, uy(26.5f));
    }
}

// the format Binocular found on this track, as a small tag after the tagline (so it never meets the tabs)
void BinocularEditor::drawFormatTag(Canvas& c) {
    const String tag = an.channels == 8 ? "7.1" : an.channels == 6 ? "5.1" : "Stereo";
    const float x = ux(79) + c.width(fonts.body, tagline()) + 7 * usc;
    const float w = c.width(fonts.tiny, tag) + 12 * usc, y = uy(26.45f) + fonts.body.getHeight() / 2;
    c.colour(th.accent2);
    c.box(x, y - 6.5f * usc, w, 13 * usc, 6.5f * usc);
    c.colour(th.accent2Text);
    c.textC(fonts.tiny, tag, x + w / 2, y);
    addHit(hSurroundTag, x, y - 6.5f * usc, w, 13 * usc);
}

// A round button that opens a panel: filled with the accent while the panel is open. Leaves the color for its symbol.
void BinocularEditor::roundButton(Canvas& c, int id, float cx, float cy, bool open) {
    const bool hot = hover == id;
    addHitCircle(id, cx, cy, 12 * usc);
    c.colour(open ? th.accent : (hot ? th.hover : th.panel));
    c.disc(cx, cy, 11 * usc);
    if (!open) {
        c.colour(th.line);
        c.ring(cx, cy, 11 * usc, c.hair);
    }
    c.colour(open ? th.accentText : (hot ? th.text : th.muted));
}

// Right: settings, help, theme.
void BinocularEditor::drawHeaderButtons(Canvas& c) {
    const float wp = wx * usc, y = uy(26);

    // settings: a gear, left of help. 2026-12-16 (Bernd's wish): the window size, the look (high contrast, dark room),
    // the colors and the DAW transport live in one panel, so the main view stays calm. Rejected: buttons for them in
    // the header (too many small things next to the tabs) and in the help panel (help is for reading, not settings).
    const float gearX = ux(598) + wp;
    roundButton(c, hSettings, gearX, y, settingsOpen);
    c.ring(gearX, y, 3.6f * usc, 1.5f * usc);
    rays(c, gearX, y, 4.8f, 6.9f, 2.0f, usc);

    // help: a "?"
    const float helpX = ux(627) + wp;
    roundButton(c, hHelp, helpX, y, helpOpen);
    c.textC(fonts.help, "?", helpX + 0.5f * usc, y);

    // theme: dark = a crescent moon, light = a sun
    const float themeX = ux(656) + wp;
    addHitCircle(hTheme, themeX, y, 12 * usc);
    c.colour(hover == hTheme ? th.text : th.muted);
    if (th.dark) {
        c.disc(themeX, y, 8 * usc);
        c.colour(th.bg);
        c.disc(themeX + 4 * usc, y - 3 * usc, 8 * usc);
    } else {
        c.ring(themeX, y, 4.2f * usc, 1.4f * usc);
        rays(c, themeX, y, 6.6f, 9, 1.4f, usc);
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
void BinocularEditor::drawStrip(Canvas& c) {
    c.card(ux(16), uy(52), fullWidth(), 44 * usc, 10 * usc, th.panel, th.line);
    float taken = drawStripNumbers(c);  // how far the left part reaches
    if (paused())
        taken = drawPausedTag(c);
    drawSpecLight(c, drawVerdict(c, taken));
}

// The three numbers, each with a dot in its color against the target; with a cinema target in dB Leq(m) (2026-12-25).
// There the third is called "overall", because "integrated" is the word of BS.1770 for its gated value.
// Returns where the last number ends.
float BinocularEditor::drawStripNumbers(Canvas& c) {
    const float y = uy(52), h = 44 * usc, labelY = y + 11 * usc, valueY = y + 29 * usc;

    const struct {
        const char* label;
        float x;
        double value;
        juce::uint32 dot;
        bool live;  // momentary and short-term follow the audio: while nothing is measured they step back (muted)
    } readings[3] = {
        {"MOMENTARY", 32, shown.momentary, loudnessColour(shown.momentary), measuringNow()},
        {"SHORT-TERM", 158, shown.shortTerm, loudnessColour(shown.shortTerm), measuringNow()},
        {shown.cinema ? "OVERALL" : "INTEGRATED", 284, shown.whole, verdict.onDialog ? th.dim : verdict.loudness.colour,
         true},
    };

    int id = hStrip0;
    float end = 0;
    for (const auto& r : readings) {
        const bool has = shown.has(r.value);
        const float x = ux(r.x);
        addHit(id, x - 8 * usc, y, 120 * usc, h);
        c.colour(has ? r.dot : th.dim, r.live ? 1.0f : 0.5f);
        c.disc(x + 2.5f * usc, labelY, 2.5f * usc);
        c.colour(hover == id ? th.text : th.dim);
        c.textL(fonts.caps, r.label, x + 9 * usc, labelY);
        c.colour(!has ? th.dim : r.live ? th.text : th.muted);
        // three digits, or a narrow window: "dB" alone, so the unit does not run into the next number (2026-12-25)
        const String value = has ? bn::oneDecimal(r.value) : String("--");
        const bool fits = c.width(fonts.valueHuge, value) + c.width(fonts.tiny, shown.unit) < 112 * usc;
        end = largeReading(c, x, valueY, value, shown.cinema && !fits ? "dB" : shown.unit);
        id++;
    }
    return end;
}

// a large number with its unit behind it (the strip, the loudness page), in the current color; the unit stays faint.
// Returns where the unit ends.
float BinocularEditor::largeReading(Canvas& c, float x, float cy, const String& value, const char* unit) {
    c.textL(fonts.valueHuge, value, x - 1 * usc, cy);
    c.colour(th.dim);
    const float unitX = x + c.width(fonts.valueHuge, value) + 4 * usc;
    c.textL(fonts.tiny, unit, unitX, cy + 5 * usc);
    return unitX + c.width(fonts.tiny, unit);
}

// Switched off, or held by the transport: a tag, always in this place (2026-12-16; before, it moved from page to page
// over the display).
float BinocularEditor::drawPausedTag(Canvas& c) {
    const String text = proc.isOn(bn::pFreeze) ? "Paused" : "Held";  // not switched off: the DAW transport holds it
    const float x = ux(410), y = uy(52) + (44 - 18) / 2.0f * usc, w = c.width(fonts.tabOn, text) + 20 * usc;
    addHit(hPausedTag, x, y, w, 18 * usc);
    c.colour(th.accent);
    c.box(x, y, w, 18 * usc, 9 * usc);
    c.colour(th.accentText);
    c.textC(fonts.tabOn, text, x + w / 2, y + 9 * usc);
    return x + w;
}

// The verdict, right-aligned: the target's name, a dot, the words and the distance to the target. Returns where the
// target's name begins, so the spec light can sit left of it. taken: how far the left part of the strip reaches.
float BinocularEditor::drawVerdict(Canvas& c, float taken) {
    const float y = uy(52), h = 44 * usc, headY = y + 11 * usc + 1 * usc, distanceY = y + 29 * usc + 1 * usc;
    const float right = ux(650) + wx * usc;
    const float w = juce::jmax(c.width(fonts.tabOn, verdict.head), c.width(fonts.valueSmall, verdict.distance));
    const juce::uint32 colour = verdict.loudness.colour;

    addHit(hVerdict, right - w - 16 * usc, y, w + 16 * usc, h);
    c.colour(colour);
    c.disc(right - w - 9 * usc, headY, 3.5f * usc);
    c.colour(th.text);
    c.textR(fonts.tabOn, verdict.head, right, headY);
    c.colour(colour == th.dim ? th.dim : th.muted);
    c.textR(fonts.valueSmall, verdict.distance, right, distanceY);

    const String name = target().name;
    const float nameRight = right - w - 18 * usc;
    // No room for the name and the spec light (its lamps and "SPEC" take 90 units): the light matters more. Found
    // 2026-12-25 with the long cinema names: the light lay under the "Paused" tag, and on the numbers in a narrow
    // window.
    if (nameRight - c.width(fonts.tiny, name) - 90 * usc < taken)
        return nameRight;
    c.colour(th.dim);
    c.textR(fonts.tiny, name, nameRight, headY);
    return nameRight - c.width(fonts.tiny, name);
}

// The spec traffic light, left of the verdict: the whole check of the loudness page in one lamp.
// 2026-12-18 (Bernd: "improve the interface further"; the place was kept free for it on 2026-12-16): the verdict
// judges the programme loudness only; the lamp adds true peak, range and the spec's maxima (bn::checkSpec, the
// same rules as the spec panel and the report), so a red true peak is seen on every page too. Three small lamps
// like a traffic light, only the one that applies lit, read without colour as well (its position).
// Rejected: one coloured dot (with red-green colour blindness only its position tells), and the light's name in
// words (the verdict next to it is already words).
void BinocularEditor::drawSpecLight(Canvas& c, float right) {
    const float y = uy(52), h = 44 * usc;
    const float r = 3.6f * usc, step = 9.5f * usc;
    const float lastX = right - 26 * usc, cy = y + h / 2;  // the center of the rightmost lamp

    addHit(hSpecLight, lastX - 2 * r - 6 * usc, y, 3 * step + 12 * usc, h);
    c.card(lastX - 2 * step - r - 4 * usc, cy - r - 4 * usc, 2 * step + 2 * r + 8 * usc, 2 * r + 8 * usc, r + 4 * usc,
           th.panel2, th.line);

    static constexpr bn::Light lamps[3] = {bn::Light::red, bn::Light::amber, bn::Light::green};
    for (int k = 0; k < 3; k++) {
        const bool lit = spec.overall == lamps[k];
        if (lit)
            c.colour(lightColour(lamps[k]));
        else
            c.colour(th.dim, 0.35f);
        c.disc(lastX - (2 - k) * step, cy, lit ? r : r * 0.7f);
    }
    c.colour(hover == hSpecLight ? th.text : th.dim);
    c.textR(fonts.caps, "SPEC", lastX - 2 * step - r - 10 * usc, cy);
}

// the window's color for a traffic light (none: faint)
juce::uint32 BinocularEditor::lightColour(bn::Light l) const {
    switch (l) {
    case bn::Light::green:
        return th.mint;
    case bn::Light::amber:
        return th.warn;
    case bn::Light::red:
        return th.red;
    case bn::Light::none:
        break;
    }
    return th.dim;
}
