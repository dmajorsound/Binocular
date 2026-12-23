// =====================================================================================================================
//  Binocular - Look.h
//
//  The look of Binocular: the color theme (dark, light, colorblind-safe), the fonts, and Canvas, a thin layer over
//  juce::Graphics that the editor draws everything with. The color values and the font sizes are in Look.cpp.
// =====================================================================================================================

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <unordered_map>

namespace bn {

// ---------------------------------------------------------------------------------------------------------------------
//  Theme: calm panels, one accent for what is switched on, color only for signals.
//  Light mode is white: every surface white, set apart by thin lines only (no gray surfaces).
// ---------------------------------------------------------------------------------------------------------------------
struct Theme {
    bool dark = true;

    // surfaces and lines
    juce::uint32 bg;      // window background
    juce::uint32 panel;   // the display and the cards on it
    juce::uint32 panel2;  // buttons, fields, empty meter tracks
    juce::uint32 line;    // frames and dividers
    juce::uint32 grid;    // grid lines inside graphs
    juce::uint32 hover;   // what the mouse is over

    // text, from strong to faint
    juce::uint32 text, muted, dim;

    // what is switched on (and the text on it); accent2: the second accent (the update note)
    juce::uint32 accent, accentText, accent2, accent2Text;

    // signal colors: mint good / in phase / on target, blue quiet / neutral, coral and red out of phase or too loud,
    // warn (amber) louder than the target
    juce::uint32 mint, blue, coral, red, warn;

    // the colors of the momentary (violet) and short-term (blue) loudness bars. 2026-12-19 (Bernd: "short and
    // momentary in another color, maybe violet and blue"): fixed colors tell the two live bars apart at a glance; the
    // judgement against the target stays with the integrated bar, the readings strip and the target line. Before,
    // both took the loudness color (mint, amber, red), so three bars of the same green looked alike. Kept apart from
    // the signal colors so the colorblind-safe palette does not change them (violet and blue stay apart in red-green
    // color blindness). Rejected: violet and blue for the readings strip too (its dots are the on-target lamps).
    juce::uint32 barM, barS;

    // the look (parameter "Look"): 0 standard, 1 high contrast, 2 dark room
    int look = 0;

    // How strongly the fixed footer reds (update note, serious error log entries) are drawn: 1, except in the dark
    // room. 2026-12-16 (Bernd's wish "a dark room mode that never glares"): the shared footer keeps its color
    // #F06E6E in every dmajorsound tool, so in the dark room only its strength is lowered, not the color itself.
    // (2026-12-23, a bug of 1.6.0: the value was there, but nothing was drawn with it.)
    float glow = 1.0f;

    // Fills every color for dark or light mode, optionally with the colorblind-safe signal colors, in one of three
    // looks.
    //
    // Why three looks (2026-12-16, Bernd's wish: "a high-contrast color scheme and a dark room mode that never
    // glares"):
    //   - Standard: the calm look as before.
    //   - High contrast: for bright rooms, projectors and tired eyes: pure black or white grounds, text at full
    //     strength, clearer lines and stronger signal colors. Light stays pure white (Bernd's rule: no gray surfaces).
    //   - Dark room: for the dubbing stage with the lights down: always dark, nothing brighter than a soft gray, the
    //     signal colors muted, so the screen never pulls the eye away from the picture. The meaning of the colors stays
    //     (mint good, red too loud), only their brightness drops.
    //   Rejected: a brightness slider (one more control to explain; three fixed looks are easier to pick in a session),
    //   and more entries in the Theme parameter (its range is fixed, old projects would load the wrong value).
    void set(bool isDark, bool colorblindSafe = false, int lookIndex = 0);

    // 0xRRGGBB plus opacity -> juce::Colour
    static juce::Colour colour(juce::uint32 rgb, float alpha = 1.0f) {
        return juce::Colour(0xFF000000u | rgb).withAlpha(alpha);
    }

    // a color between two (t = 0: the first, 1: the second)
    static juce::uint32 mix(juce::uint32 a, juce::uint32 b, double t) {
        t = juce::jlimit(0.0, 1.0, t);
        auto ch = [&](int s) {
            return (juce::uint32)std::floor(((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t + 0.5) << s;
        };
        return ch(16) | ch(8) | ch(0);
    }

    // a correlation value: from 0 up blue turns mint toward +1, below 0 coral turns red toward -1
    juce::uint32 correlation(double v) const { return v >= 0 ? mix(blue, mint, v / 0.6) : mix(coral, red, -v / 0.6); }

    // a loudness against the target: mint on target, amber and red louder, blue much quieter
    juce::uint32 loudness(double L, double target, double tol) const {
        if (L <= -70)
            return dim;
        if (L - target > tol + 2)
            return red;
        if (L - target > tol)
            return warn;
        if (L - target < -(tol + 6))
            return blue;
        return mint;
    }
};

// ---------------------------------------------------------------------------------------------------------------------
//  Fonts: Atkinson Hyperlegible Next for words, Atkinson Hyperlegible Mono for numbers (both embedded in the plug-in;
//  since 2026-12-19, before Mulish and Red Hat Mono; see Fonts::make for why). Sizes are set for the current
//  window scale in set(); the sizes below are in layout units of the 680 x 520 window.
// ---------------------------------------------------------------------------------------------------------------------
struct Fonts {
    // words (Atkinson Hyperlegible Next)
    juce::Font title{juce::FontOptions()};      // 17  the name in the header
    juce::Font body{juce::FontOptions()};       // 9.5 running text
    juce::Font tabOn{juce::FontOptions()};      // 9.5 a selected tab or button
    juce::Font label{juce::FontOptions()};      // 9   control labels
    juce::Font small{juce::FontOptions()};      // 9   values in lists and buttons
    juce::Font note{juce::FontOptions()};       // 8.5 notes, the status line
    juce::Font tiny{juce::FontOptions()};       // 8   labels in the readings
    juce::Font caps{juce::FontOptions()};       // 7.5 small capitals with spacing ("INTEGRATED")
    juce::Font helpTitle{juce::FontOptions()};  // 14  the help panel's title
    juce::Font help{juce::FontOptions()};       // 11  the help panel's headings

    // numbers (Atkinson Hyperlegible Mono)
    juce::Font axis{juce::FontOptions()};        // 7.5 scales
    juce::Font meter{juce::FontOptions()};       // 7   meter scales and channel names
    juce::Font knobValue{juce::FontOptions()};   // 9.5 the value under a knob
    juce::Font valueTiny{juce::FontOptions()};   // 9   readings in a line
    juce::Font valueSmall{juce::FontOptions()};  // 10
    juce::Font value{juce::FontOptions()};       // 13
    juce::Font valueHuge{juce::FontOptions()};   // 27  the large loudness numbers

    void set(float usc);                                 // all fonts for this scale (usc: pixels per layout unit)
    static juce::Font make(const char* face, float em);  // one embedded face at a size

private:
    float setFor = 0;  // the scale the fonts were made for
};

// ---------------------------------------------------------------------------------------------------------------------
//  TextWidths: how wide a text is in a font, remembered between frames. Why (2026-12-23, performance): every text is
//  measured before it is drawn, and measuring means shaping it glyph by glyph; most texts are the same in every frame.
//  JUCE remembers the shaped text for drawing (Graphics::drawText), but not its width. Rejected: a table shared by all
//  windows (it would hold fonts after JUCE has shut down).
// ---------------------------------------------------------------------------------------------------------------------
class TextWidths {
public:
    float of(const juce::Font& font, const juce::String& text);

private:
    struct Key {
        juce::Font font;
        juce::String text;

        bool operator==(const Key& other) const { return text == other.text && font == other.font; }
    };

    struct Hash {
        size_t operator()(const Key& key) const;
    };

    std::unordered_map<Key, float, Hash> widths;
};

// ---------------------------------------------------------------------------------------------------------------------
//  Canvas: drawing in pixels with the theme's colors. Rectangles are x, y, width, height; text is vertically centered
//  on the given y, so rows line up however tall the font is.
// ---------------------------------------------------------------------------------------------------------------------
struct Canvas {
    juce::Graphics& g;
    float hair;          // one physical pixel
    TextWidths& widths;  // the window's measured texts

    // the color for what follows
    void colour(juce::uint32 rgb, float a = 1.0f) { g.setColour(Theme::colour(rgb, a)); }

    // filled shapes and thin lines
    void rect(float x, float y, float w, float h) {
        if (w > 0 && h > 0)
            g.fillRect(x, y, w, h);
    }

    void hline(float x, float y, float w) { rect(x, y, w, hair); }

    void vline(float x, float y, float h) { rect(x, y, hair, h); }

    // a rounded box (r: corner radius) and its outline, one pixel wide
    void box(float x, float y, float w, float h, float r) {
        if (w > 0 && h > 0)
            g.fillRoundedRectangle(x, y, w, h, juce::jmin(r, w / 2, h / 2));
    }

    void frame(float x, float y, float w, float h, float r) {
        const float t = hair;
        g.drawRoundedRectangle(x + t / 2, y + t / 2, w - t, h - t, juce::jmin(r, w / 2, h / 2), t);
    }

    // a box with its outline: every panel, button and field is one
    void card(float x, float y, float w, float h, float r, juce::uint32 fill, juce::uint32 outline) {
        colour(fill);
        box(x, y, w, h, r);
        colour(outline);
        frame(x, y, w, h, r);
    }

    // circles: filled, and an outline of the given width
    void disc(float cx, float cy, float r) { g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r); }

    void ring(float cx, float cy, float r, float width) { g.drawEllipse(cx - r, cy - r, 2 * r, 2 * r, width); }

    // an arc: angles in radians, 0 at the top, clockwise
    void arc(float cx, float cy, float r, float a1, float a2, float width) {
        juce::Path p;
        p.addCentredArc(cx, cy, r, r, 0, a1, a2, true);
        g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }

    void line(float x1, float y1, float x2, float y2, float width) { g.drawLine(x1, y1, x2, y2, width); }

    // a filled polygon from x, y pairs
    void polygon(std::initializer_list<float> xy) {
        juce::Path p;
        auto it = xy.begin();
        p.startNewSubPath(it[0], it[1]);
        for (size_t i = 2; i + 1 < xy.size(); i += 2)
            p.lineTo(it[i], it[i + 1]);
        p.closeSubPath();
        g.fillPath(p);
    }

    // ---- text, vertically centered on cy: centered on cx (textC), from x (textL), or ending at rx (textR)

    // the width a text takes in a font
    float width(const juce::Font& f, const juce::String& s) { return widths.of(f, s); }

    void text(const juce::Font& f, const juce::String& s, float x, float cy, juce::Justification j) {
        g.setFont(f);
        const float w = width(f, s) + 4, h = f.getHeight();
        const float left = j == juce::Justification::centred ? x - w / 2 : j == juce::Justification::right ? x - w : x;
        g.drawText(s, juce::Rectangle<float>(left, cy - h / 2, w, h),
                   j == juce::Justification::centred ? juce::Justification::centred
                   : j == juce::Justification::right ? juce::Justification::centredRight
                                                     : juce::Justification::centredLeft,
                   false);
    }

    void textC(const juce::Font& f, const juce::String& s, float cx, float cy) {
        text(f, s, cx, cy, juce::Justification::centred);
    }

    void textL(const juce::Font& f, const juce::String& s, float x, float cy) {
        text(f, s, x, cy, juce::Justification::left);
    }

    void textR(const juce::Font& f, const juce::String& s, float rx, float cy) {
        text(f, s, rx, cy, juce::Justification::right);
    }
};

}  // namespace bn
