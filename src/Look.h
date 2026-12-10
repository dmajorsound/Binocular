// =====================================================================================================================
//  Binocular - Look.h
//
//  The look of Binocular: the color theme (dark, light, colorblind-safe), the fonts, and Canvas, a thin layer over
//  juce::Graphics that the editor draws everything with.
// =====================================================================================================================

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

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

    // fills every color for dark or light mode, optionally with the colorblind-safe signal colors
    void set(bool isDark, bool colorblindSafe = false) {
        dark = isDark;
        if (dark) {
            bg = 0x121418;
            panel = 0x1C1F24;
            panel2 = 0x262A30;
            line = 0x30343B;
            grid = 0x24282E;
            hover = 0x30343B;
            text = 0xE8EAED;
            muted = 0x9AA0A8;
            dim = 0x686E77;
            mint = 0x8FE3B0;
            blue = 0x8CC8F2;
            coral = 0xF59A6B;
            red = 0xF06E6E;
            warn = 0xF2B36B;
        } else {
            bg = 0xFFFFFF;
            panel = 0xFFFFFF;
            panel2 = 0xFFFFFF;
            line = 0xDFE3E8;
            grid = 0xF0F2F5;
            hover = 0xEAF4FC;
            text = 0x1C1F24;
            muted = 0x626870;
            dim = 0x969BA2;
            mint = 0x1F9D63;
            blue = 0x3880C4;
            coral = 0xE2784A;
            red = 0xD64848;
            warn = 0xD48C28;
        }
        accent = 0x8CC8F2;
        accentText = 0x0F2638;
        accent2 = 0x2F5675;
        accent2Text = 0xFFFFFF;
        if (colorblindSafe) {
            // Okabe-Ito colors, safe for red-green color blindness: good = sky blue, quiet = purple, louder = yellow,
            // too loud / out of phase = orange and vermillion
            if (dark) {
                mint = 0x56B4E9;
                blue = 0xCC79A7;
                coral = 0xE69F00;
                red = 0xD55E00;
                warn = 0xF0E442;
            } else {
                mint = 0x0072B2;
                blue = 0xA0507F;
                coral = 0xC77F00;
                red = 0xC04A00;
                warn = 0x9C8200;
            }
        }
    }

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
//  Fonts: Mulish for words, Red Hat Mono for numbers (both embedded in the plug-in). Sizes are set for the current
//  window scale in set(); the sizes below are in layout units of the 680 x 520 window.
// ---------------------------------------------------------------------------------------------------------------------
struct Fonts {
    // words (Mulish)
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

    // numbers (Red Hat Mono)
    juce::Font axis{juce::FontOptions()};        // 7.5 scales
    juce::Font meter{juce::FontOptions()};       // 7   meter scales and channel names
    juce::Font knobValue{juce::FontOptions()};   // 9.5 the value under a knob
    juce::Font valueTiny{juce::FontOptions()};   // 9   readings in a line
    juce::Font valueSmall{juce::FontOptions()};  // 10
    juce::Font value{juce::FontOptions()};       // 13
    juce::Font valueLarge{juce::FontOptions()};  // 20  the loudness numbers
    juce::Font valueHuge{juce::FontOptions()};   // 27  integrated loudness

    void set(float usc);                                 // all fonts for this scale (usc: pixels per layout unit)
    static juce::Font make(const char* face, float em);  // one embedded face at a size
};

// ---------------------------------------------------------------------------------------------------------------------
//  Canvas: drawing in pixels with the theme's colors. Rectangles are x, y, width, height; text is vertically centered
//  on the given y, so rows line up however tall the font is.
// ---------------------------------------------------------------------------------------------------------------------
struct Canvas {
    juce::Graphics& g;
    float hair;  // one physical pixel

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
    static float width(const juce::Font& f, const juce::String& s) {
        return juce::GlyphArrangement::getStringWidth(f, s);
    }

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
