// =====================================================================================================================
//  Binocular - Look.cpp
//
//  The values behind the look: the colors of every theme, and the embedded fonts with their sizes.
// =====================================================================================================================

#include "Look.h"

#include "BinaryData.h"
#include <cstring>
#include <map>

namespace bn {

// ---- colors

// every color for dark or light mode in one of the three looks (why three: see Look.h)
void Theme::set(bool isDark, bool colorblindSafe, int lookIndex) {
    look = lookIndex;
    glow = 1.0f;
    if (look == 2)
        isDark = true;  // the dark room is always dark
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
        barM = 0xB39DF2;
        barS = 0x6FA8F2;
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
        barM = 0x7A5CCB;
        barS = 0x2F78C8;
    }
    accent = 0x8CC8F2;
    accentText = 0x0F2638;
    accent2 = 0x2F5675;
    accent2Text = 0xFFFFFF;
    if (look == 1 && dark) {
        // high contrast, dark: black ground, white text, lines that stay visible on a projector
        bg = 0x000000;
        panel = 0x0B0C0E;
        panel2 = 0x1A1C20;
        line = 0x5C626B;
        grid = 0x2A2D33;
        hover = 0x343840;
        text = 0xFFFFFF;
        muted = 0xD2D6DB;
        dim = 0xA9AFB7;
        mint = 0x5CF2A0;
        blue = 0x74C6FF;
        coral = 0xFF9A5C;
        red = 0xFF5E5E;
        warn = 0xFFC75C;
        barM = 0xC8AEFF;
        barS = 0x5CAEFF;
        accent = 0x74C6FF;
        accentText = 0x000000;
        accent2 = 0x1F4F7A;
    } else if (look == 1) {
        // high contrast, light: still pure white surfaces, black text, darker lines and signal colors
        line = 0x6B7079;
        grid = 0xC9CDD3;
        hover = 0xDDEBF8;
        text = 0x000000;
        muted = 0x2C3036;
        dim = 0x4D525A;
        mint = 0x007A45;
        blue = 0x0B5CA8;
        coral = 0xB84A14;
        red = 0xB51F1F;
        warn = 0x8F5A00;
        barM = 0x5A33B3;
        barS = 0x0B5CA8;
        accent = 0x0B5CA8;
        accentText = 0xFFFFFF;
        accent2 = 0x0B3F6E;
    } else if (look == 2) {
        // dark room: near black, text a soft gray (never white), signal colors at about half their strength
        bg = 0x08090A;
        panel = 0x0D0E10;
        panel2 = 0x141619;
        line = 0x1F2226;
        grid = 0x16181B;
        hover = 0x1F2226;
        text = 0x8C9199;
        muted = 0x646A72;
        dim = 0x4A4F56;
        mint = 0x4F8C68;
        blue = 0x4F7894;
        coral = 0x94634B;
        red = 0x9C4F4F;
        warn = 0x94784C;
        barM = 0x6C6096;
        barS = 0x456C94;
        accent = 0x34536A;
        accentText = 0xA9BAC7;
        accent2 = 0x1E3242;
        accent2Text = 0x9FAFBB;
        glow = 0.55f;
    }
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
        // the dark room keeps the colorblind-safe colors apart, only dimmer
        if (look == 2) {
            mint = mix(bg, mint, 0.6);
            blue = mix(bg, blue, 0.6);
            coral = mix(bg, coral, 0.6);
            red = mix(bg, red, 0.6);
            warn = mix(bg, warn, 0.6);
        }
    }
}

// ---- fonts

// One embedded font face at an em size. The typefaces are created once and shared by every window.
juce::Font Fonts::make(const char* face, float em) {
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
void Fonts::set(float usc) {
    // the window asks every frame, the scale only changes with the window size (2026-12-23, performance: before, all
    // seventeen fonts were made anew 60 times per second)
    if (usc == setFor)
        return;
    setFor = usc;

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
    caps = make("Atkinson SemiBold", atLeast(7.5f));
    caps.setExtraKerningFactor(0.12f);
}

// the text decides almost alone; the height tells the same text in two sizes apart
size_t TextWidths::Hash::operator()(const Key& key) const {
    return key.text.hash() ^ std::hash<float>()(key.font.getHeight());
}

// the width, measured only the first time
float TextWidths::of(const juce::Font& font, const juce::String& text) {
    // the readings bring new numbers all the time and every window size new fonts: start over before the table grows
    // large
    constexpr size_t kMost = 2000;
    if (widths.size() >= kMost)
        widths.clear();

    const auto [entry, isNew] = widths.try_emplace(Key{font, text}, 0.0f);
    if (isNew)
        entry->second = juce::GlyphArrangement::getStringWidth(font, text);
    return entry->second;
}

}  // namespace bn
