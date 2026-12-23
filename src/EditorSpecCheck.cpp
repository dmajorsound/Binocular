// =====================================================================================================================
//  Binocular - EditorSpecCheck.cpp
//
//  The spec check on the loudness page (2026-12-16, Bernd's wish): the target's values next to the measured ones, one
//  traffic light per row (green meets the spec, amber a warning or advice, red outside the spec), and the light of the
//  whole. The rules behind the lights are in SpecCheck.cpp; this file only draws them.
// =====================================================================================================================

#include "PluginEditor.h"

using bn::Canvas;
using juce::String;

// A column at the left of the content area: a header with the light of the whole, then one row per rule. Thin lines
// only, no filled panel, as everywhere in the light theme.
void BinocularEditor::drawSpecCheck(Canvas& c, float x, float y, float w, float h) {
    addHit(hSpecPanel, x, y, w, h);
    c.colour(th.line);
    c.frame(x, y, w, h, 8 * usc);

    // ---- header: what this is, and the light of the whole
    const float headY = y + 14 * usc, right = x + w - 12 * usc;
    const String word = bn::lightName(spec.overall);
    c.colour(th.dim);
    c.textL(fonts.caps, "SPEC CHECK", x + 12 * usc, headY);
    c.colour(lightColour(spec.overall));
    c.textR(fonts.tabOn, word, right, headY);
    c.disc(right - c.width(fonts.tabOn, word) - 7 * usc, headY, 3 * usc);
    c.colour(th.line);
    c.hline(x + 8 * usc, y + 26 * usc, w - 16 * usc);

    // ---- the rows share what is left
    const int n = (int)spec.rows.size();
    const float top = y + 30 * usc, rowH = juce::jmin(44 * usc, (y + h - 6 * usc - top) / juce::jmax(1, n));
    for (int k = 0; k < n; k++) {
        const float rowY = top + k * rowH;
        if (k > 0) {
            c.colour(th.grid);
            c.hline(x + 8 * usc, rowY, w - 16 * usc);
        }
        drawSpecRow(c, hSpecRow0 + k, spec.rows[(size_t)k], x, rowY, w, rowH);
    }
}

// One rule: the light, what it is and the measured value on the first line; the target and the difference below.
void BinocularEditor::drawSpecRow(Canvas& c, int id, const bn::CheckRow& row, float x, float y, float w, float h) {
    const auto text = [](const std::string& s) {
        return String::fromUTF8(s.c_str());
    };
    const float line1 = y + h * 0.36f, line2 = y + h * 0.72f, left = x + 25 * usc, right = x + w - 12 * usc;
    addHit(id, x, y, w, h);
    if (hover == id) {
        c.colour(th.hover);
        c.box(x + 4 * usc, y + 2 * usc, w - 8 * usc, h - 4 * usc, 6 * usc);
    }
    c.colour(lightColour(row.light));
    c.disc(x + 15 * usc, line1, 3.2f * usc);
    c.colour(th.text);
    c.textL(fonts.small, text(row.label), left, line1);
    c.colour(row.got == "--" ? th.dim : th.text);
    c.textR(fonts.valueTiny, text(row.got), right, line1);
    c.colour(th.muted);
    c.textL(fonts.tiny, text("target " + row.want), left, line2);
    if (!row.diff.empty()) {
        c.colour(lightColour(row.light));
        c.textR(fonts.tiny, text(row.diff), right, line2);
    }
}
