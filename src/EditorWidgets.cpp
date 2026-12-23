// =====================================================================================================================
//  Binocular - EditorWidgets.cpp
//
//  The controls that look and work the same everywhere in the window: buttons, joined buttons, knobs, drop-down boxes
//  and their lists. Each one registers its own clickable area.
// =====================================================================================================================

#include "PluginEditor.h"

using bn::Canvas;
using juce::String;

// ---- buttons

// a button: switched on it is filled with the accent
void BinocularEditor::button(Canvas& c, int id, float x, float y, float w, float h, bool on, const String& text) {
    addHit(id, x, y, w, h);
    if (on) {
        c.colour(th.accent);
        c.box(x, y, w, h, 8 * usc);
    } else
        c.card(x, y, w, h, 8 * usc, hover == id ? th.hover : th.panel2, th.line);
    c.colour(on ? th.accentText : th.text);
    c.textC(on ? fonts.tabOn : fonts.small, text, x + w / 2, y + h / 2);
}

// A choice of 2 to 4 as one row of joined buttons (like the page tabs): the one that is on is filled with the accent.
// The ids are firstId, firstId + 1, ... in the order of the labels; on = -1: none is on. Bit k of disabled greys
// entry k out: it cannot be picked.
void BinocularEditor::segmented(Canvas& c, int firstId, float x, float y, std::initializer_list<const char*> labels,
                                int on, int disabled) {
    const int n = (int)labels.size();
    const float w = (n >= 4 ? 84 : 92) * usc, h = 22 * usc;  // four entries a little narrower, so they fit
    const float groupH = h + 4 * usc;
    c.card(x, y - h / 2 - 2 * usc, n * w + 4 * usc, groupH, groupH / 2, th.panel, th.line);

    for (int k = 0; k < n; k++) {
        const char* label = labels.begin()[k];
        const int id = firstId + k;
        const float left = x + 2 * usc + k * w;
        if (disabled & (1 << k)) {
            c.colour(th.dim, 0.6f);
            c.textC(fonts.small, label, left + w / 2, y);
            continue;  // no hit area: it cannot be picked
        }
        const bool chosen = k == on, hot = hover == id;
        addHit(id, left, y - h / 2, w, h);
        if (chosen || hot) {
            c.colour(chosen ? th.accent : th.hover);
            c.box(left, y - h / 2, w, h, h / 2);
        }
        c.colour(chosen ? th.accentText : hot ? th.text : th.muted);
        c.textC(chosen ? fonts.tabOn : fonts.small, label, left + w / 2, y);
    }
}

// ---- meters and knobs

// the empty ground of a meter or a field; in light mode it needs an outline to be seen on white
void BinocularEditor::meterTrack(Canvas& c, float x, float y, float w, float h, float r) {
    c.colour(th.panel2);
    c.box(x, y, w, h, r);
    if (!th.dark) {
        c.colour(th.line);
        c.frame(x, y, w, h, r);
    }
}

// A knob of the controls: a track from 7 to 5 o'clock, filled up to the value (f: 0..1), the label above and the value
// below.
void BinocularEditor::knob(Canvas& c, int id, float cx, double f, const String& label, const String& value) {
    constexpr float kStart = -2.356f, kSweep = 4.712f;  // radians, 0 = up
    const float cy = uy(cTop + 52), r = 17 * usc, angle = kStart + kSweep * (float)f;
    const bool hot = hover == id || dragId == id || (id == hBands && dragId == hSelectivity);
    c.colour(th.muted);
    c.textC(fonts.label, label, cx, uy(cTop + 16));
    c.colour(!hot ? (th.dark ? th.panel2 : th.line) : (th.dark ? th.line : 0xC9DDEEu));
    c.arc(cx, cy, r, kStart, -kStart, 3 * usc);
    if (f > 0.002) {
        c.colour(th.accent);
        c.arc(cx, cy, r, kStart, angle, 3 * usc);
    }
    c.colour(th.text);
    c.line(cx, cy, cx + std::sin(angle) * (r - 6 * usc), cy - std::cos(angle) * (r - 6 * usc), 1.6f * usc);
    c.textC(fonts.knobValue, value, cx, uy(cTop + 88));
    addHitCircle(id, cx, cy, r + 8 * usc);
}

// =====================================================================================================================
//  Drop-down lists
// =====================================================================================================================

// the closed list: the setting and a small triangle
void BinocularEditor::dropdown(Canvas& c, List list, int id, float x, float y, float w, float h, const String& text,
                               const juce::Font& f) {
    listBox(list) = {x, y, w, h};
    addHit(id, x, y, w, h);
    c.card(x, y, w, h, 8 * usc, hover == id || listOpen == list ? th.hover : th.panel2, th.line);
    c.colour(th.text);
    c.textC(f, text, x + (w - 12 * usc) / 2, y + h / 2);
    c.colour(th.muted);
    c.polygon({x + w - 15 * usc, y + h / 2 - 2 * usc, x + w - 9 * usc, y + h / 2 - 2 * usc, x + w - 12 * usc,
               y + h / 2 + 2 * usc});
}

// the list that a click on this area opens
BinocularEditor::List BinocularEditor::listOf(int id) {
    switch (id) {
    case hSpan:
        return List::span;
    case hMeasure:
        return List::measure;
    case hTarget:
        return List::target;
    case hTimecode:
        return List::timecode;
    case hDownmix:
        return List::downmix;
    case hMeterOrder:
        return List::meterOrder;
    default:
        return List::none;
    }
}

// a list closes when the box it belongs to is no longer on the page, or folded away with the controls
bool BinocularEditor::listFits(List list) const {
    if (list == List::downmix)
        return downmixShown() && controlsShown();
    return page() == Page::loudness && (list == List::timecode || controlsShown());
}

// the entries of a list from top to bottom, with the current choice marked
std::vector<BinocularEditor::ListEntry> BinocularEditor::listEntries(List list) const {
    std::vector<ListEntry> entries;
    const auto title = [&](const char* text) {
        entries.push_back({text, true, false});
    };
    const auto choices = [&](const auto& names, int chosen) {
        int k = 0;
        for (const char* name : names)
            entries.push_back({name, false, k++ == chosen});
    };

    switch (list) {
    case List::span: {
        // the spans, then the whole mix (2026-12-16): a span shows as chosen only while the span view is on
        const bool whole = proc.isOn(bn::pWholeMix);
        choices(kSpanNames, whole ? -1 : proc.choice(bn::pSpan));
        entries.push_back({"Whole mix", false, whole});
        break;
    }
    case List::measure:
        choices(kMeasureNames, proc.choice(bn::pMeasure));
        break;
    case List::target: {
        static const char* const groups[3] = {"Broadcast", "Film and series", "Music streaming"};
        for (int k = 0; k < bn::kNumTargets; k++) {
            for (int g = 0; g < 3; g++)
                if (k == bn::kTargetGroupStart[g])
                    title(groups[g]);
            const int index = bn::kTargetOrder[k];
            entries.push_back({bn::kTargets[index].name, false, index == proc.choice(bn::pTarget)});
        }
        break;
    }
    case List::timecode: {
        static const char* const startNames[3] = {"00:00:00:00", "01:00:00:00", "10:00:00:00"};
        title("Frame rate");
        choices(kFpsNames, proc.choice(bn::pFps));
        title("Start");
        choices(startNames, proc.choice(bn::pTcStart));
        break;
    }
    case List::downmix:
        choices(kDownmixNames, proc.choice(bn::pDownmix));
        break;
    case List::meterOrder: {
        static const char* const orders51[2] = {"ITU   L R C LFE Ls Rs", "Film   L C R Ls Rs LFE"};
        static const char* const orders71[2] = {"ITU   L R C LFE Lss Rss Lrs Rrs", "Film   L C R Lss Rss Lrs Rrs LFE"};
        choices(an.channels == 8 ? orders71 : orders51, proc.choice(bn::pMeterOrder));
        break;
    }
    case List::none:
        break;
    }
    return entries;
}

// The open list (if any), drawn over everything below it, under the box it belongs to. Clicks land in listPick().
void BinocularEditor::drawList(Canvas& c) {
    if (listOpen == List::none)
        return;
    const auto entries = listEntries(listOpen);
    const auto rowHeight = [&](const ListEntry& e) {
        return (e.title ? 18 : 20) * usc;
    };
    float h = 8 * usc;
    for (const auto& e : entries)
        h += rowHeight(e);

    const auto box = listBox(listOpen);
    float x = box.getX(), y = box.getBottom() + 4 * usc, w = box.getWidth();
    if (listOpen == List::span)
        w = 72 * usc;
    else if (listOpen == List::meterOrder)
        w = (an.channels == 8 ? 200 : 150) * usc;
    else if (listOpen == List::timecode) {  // sits at the bottom right: it stays inside the display
        w = 120 * usc;
        x = box.getRight() - w;
        y = juce::jmax(uy(dTop + 4), juce::jmin(y, uy(332 + ex) - h));
    }

    c.card(x, y, w, h, 8 * usc, th.panel, th.line);
    addHit(hList, x, y, w, h);
    float rowY = y + 4 * usc;
    int id = hListItem0;  // counts the entries, not the titles
    for (const auto& e : entries) {
        if (!e.title) {
            addHit(id, x, rowY, w, 20 * usc);
            if (hover == id) {
                c.colour(th.hover);
                c.box(x + 4 * usc, rowY, w - 8 * usc, 20 * usc, 6 * usc);
            }
            id++;
        }
        c.colour(e.title ? th.dim : e.on ? th.blue : th.text);
        c.textL(e.title ? fonts.note : e.on ? fonts.tabOn : fonts.small, e.text, x + 12 * usc, rowY + 10 * usc);
        rowY += rowHeight(e);
    }
}

// an entry of the open list was clicked: k counts the entries (not the titles) from the top
void BinocularEditor::listPick(int k) {
    switch (listOpen) {
    case List::span:
        // the last entry is the whole mix; a span goes back to the span view
        if (k < (int)std::size(kSpanNames))
            proc.set(bn::pSpan, k);
        proc.set(bn::pWholeMix, k < (int)std::size(kSpanNames) ? 0 : 1);
        break;
    case List::measure:
        proc.set(bn::pMeasure, k);
        break;
    case List::target:
        proc.set(bn::pTarget, bn::kTargetOrder[juce::jlimit(0, bn::kNumTargets - 1, k)]);
        break;
    case List::timecode:
        if (k < (int)std::size(kFpsNames))
            proc.set(bn::pFps, k);
        else
            proc.set(bn::pTcStart, k - (int)std::size(kFpsNames));
        break;
    case List::downmix:
        proc.set(bn::pDownmix, k);
        break;
    case List::meterOrder:
        proc.set(bn::pMeterOrder, k);
        break;
    case List::none:
        break;
    }
}
