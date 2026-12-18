// =====================================================================================================================
//  Binocular - PluginEditorLoudness.cpp
//
//  Three parts of the loudness page, added on 2026-12-16 at Bernd's wish:
//
//    Spec check   the target's values next to the measured ones, one traffic light per row (green meets the spec,
//                 amber a warning or advice, red outside the spec), and the light of the whole
//    Whole mix    the history graph over everything measured (not only the chosen span), with markers for outliers:
//                 true peak over the limit, short-term over a spec's maximum, loud moments that stick out of the mix
//    Report       the Report button: the loudness report of this mix as a PDF, the values as CSV, the timeline as CSV
//
//  Why a file of its own: the rest of the window (PluginEditor.cpp) is being reworked at the same time (resizable
//  window, contrast, layout). Keeping these parts here lets both changes go in without fighting over the same lines.
//  The rules behind the lights and the markers are in SpecCheck.cpp, the report files in Report.cpp; this file only
//  draws them and handles the clicks.
// =====================================================================================================================

#include "PluginEditor.h"

#include "ErrorLog.h"
#include "Report.h"

#ifndef JucePlugin_VersionString
#define JucePlugin_VersionString "0.0.0"
#endif

using juce::String;

namespace {

// the window's color for a traffic light
juce::uint32 lightColour(const bn::Theme& th, bn::Light l) {
    return l == bn::Light::green ? th.mint : l == bn::Light::amber ? th.warn : l == bn::Light::red ? th.red : th.dim;
}

// the color of an outlier marker: red for true peak, coral for a spec's short-term maximum, amber for a loud moment
juce::uint32 markerColour(const bn::Theme& th, bn::OutlierKind k) {
    return k == bn::OutlierKind::truePeak ? th.red : k == bn::OutlierKind::shortTerm ? th.coral : th.warn;
}

const char* kindText(bn::OutlierKind k) {
    return k == bn::OutlierKind::truePeak    ? "True peak over the limit"
           : k == bn::OutlierKind::shortTerm ? "Short-term over the maximum"
                                             : "Loud moment";
}

}  // namespace

// =====================================================================================================================
//  Spec check
// =====================================================================================================================

// A column at the left of the content area: a header with the light of the whole, then one row per rule. Each row:
// the light, what it is and the measured value on the first line; the target and the difference below. Thin lines
// only, no filled panel, as everywhere in the light theme.
void BinocularEditor::drawSpec(bn::Canvas& c, float x, float y, float w, float h, const bn::Target& tg) {
    lastSpec = bn::checkSpec(an, tg);
    const float u = usc;
    addHit(hSpecPanel, x, y, w, h);
    c.colour(th.line);
    c.frame(x, y, w, h, 8 * u);

    // ---- header: what this is, and the light of the whole
    const float hy = y + 14 * u;
    c.colour(th.dim);
    c.textL(fonts.caps, "SPEC CHECK", x + 12 * u, hy);
    {
        const String word =
            lastSpec.overall == bn::Light::none ? String("--") : String(bn::lightName(lastSpec.overall));
        const juce::uint32 col = lightColour(th, lastSpec.overall);
        c.colour(col);
        c.textR(fonts.tabOn, word, x + w - 12 * u, hy);
        c.disc(x + w - 12 * u - bn::Canvas::width(fonts.tabOn, word) - 7 * u, hy, 3 * u);
    }
    c.colour(th.line);
    c.hline(x + 8 * u, y + 26 * u, w - 16 * u);

    // ---- the rows
    const int n = (int)lastSpec.rows.size();
    if (n == 0)
        return;
    const float top = y + 30 * u, rowH = juce::jmin(44 * u, (y + h - 6 * u - top) / n);
    for (int k = 0; k < n; k++) {
        const auto& r = lastSpec.rows[(size_t)k];
        const float ry = top + k * rowH;
        if (k > 0) {
            c.colour(th.grid);
            c.hline(x + 8 * u, ry, w - 16 * u);
        }
        addHit(hSpecRow0 + k, x, ry, w, rowH);
        if (hover == hSpecRow0 + k) {
            c.colour(th.hover);
            c.box(x + 4 * u, ry + 2 * u, w - 8 * u, rowH - 4 * u, 6 * u);
        }
        const float l1 = ry + rowH * 0.36f, l2 = ry + rowH * 0.72f;
        c.colour(lightColour(th, r.light));
        c.disc(x + 15 * u, l1, 3.2f * u);
        c.colour(th.text);
        c.textL(fonts.small, String::fromUTF8(r.label.c_str()), x + 25 * u, l1);
        c.colour(r.got == "--" ? th.dim : th.text);
        c.textR(fonts.valueTiny, String::fromUTF8(r.got.c_str()), x + w - 12 * u, l1);
        c.colour(th.muted);
        c.textL(fonts.tiny, String::fromUTF8(("target " + r.want).c_str()), x + 25 * u, l2);
        if (!r.diff.empty()) {
            c.colour(lightColour(th, r.light));
            c.textR(fonts.tiny, String::fromUTF8(r.diff.c_str()), x + w - 12 * u, l2);
        }
    }
    juce::ignoreUnused(tg);
}

// =====================================================================================================================
//  Whole mix
// =====================================================================================================================

// The graph area in "Whole mix" view: everything measured, the start on the left, the newest on the right. The
// columns and the outliers are worked out four times per second (and at once when the target or the width changes),
// not every frame: a long mix has up to 180000 slots to read. The look is the span graph's: a soft fill, a line in the
// color of each moment. Markers sit at the top edge: true peak in the first row, the loudness outliers below it.
void BinocularEditor::drawWholeMix(bn::Canvas& c, float x, float y, float w, float h, double lo, double hi,
                                   const bn::Target& tg) {
    const float u = usc;
    const int ti = (int)std::floor(proc.get(bn::pTarget) + 0.5);
    const int measure = (int)std::floor(proc.get(bn::pMeasure) + 0.5);
    const int fps = juce::jlimit(0, 5, (int)std::floor(proc.get(bn::pFps) + 0.5));
    const int start = juce::jlimit(0, 2, (int)std::floor(proc.get(bn::pTcStart) + 0.5));
    const int want = juce::jlimit(16, 720, (int)(w / (1.5f * u)));
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - wmTime > 250 || ti != wmTarget || want != wmColsWanted) {
        wmCols = bn::mixColumns(an, want, wmFirst, wmLast);
        wmOut = bn::findOutliers(an, tg, &wmOutTotal);
        wmTime = now;
        wmTarget = ti;
        wmColsWanted = want;
    }
    auto map = [&](double L) {
        return y + h - h * (float)juce::jlimit(0.0, 1.0, (L - lo) / (hi - lo));
    };
    const float y1 = y + h;
    addHit(hHistory, x, y, w, h);
    const double colourTol = tg.leqMax != 0 ? 99.0 : tg.tol;  // cinema: no LUFS target, see drawLoudness (2026-12-18)

    if (wmCols.empty()) {
        c.colour(th.dim);
        c.textC(fonts.note, "The whole mix shows here once Binocular measures.", x + w / 2, y + h / 2);
        return;
    }

    // ---- the loudness, column by column: a soft fill and a line through the middle of each column
    const int N = (int)wmCols.size();
    const float cw = w / N;
    auto colY = [&](int k) {
        const double L = wmCols[(size_t)k].lufs;
        return L > -70 ? map(L) : -1.0f;
    };
    for (int k = 0; k < N; k++) {
        const float yk = colY(k);
        if (yk < 0)
            continue;
        const float yp = k > 0 && colY(k - 1) >= 0 ? (yk + colY(k - 1)) / 2 : yk;
        const float yn = k < N - 1 && colY(k + 1) >= 0 ? (yk + colY(k + 1)) / 2 : yk;
        const juce::uint32 col = th.loudness(wmCols[(size_t)k].lufs, tg.lufs, colourTol);
        const float x0 = x + k * cw, xm = x0 + cw / 2, x1 = x0 + cw;
        const float x2 = k < N - 1 ? x1 + juce::jmax(c.hair, 0.3f * cw) : x1;  // a pixel over the next: no seams
        c.colour(bn::Theme::mix(th.panel, col, th.dark ? 0.32 : 0.30));
        c.polygon({x0, y1, x0, yp, xm, yk, x1, yn, x2, yn, x2, y1});
        c.colour(col);
        c.line(x0, yp, xm, yk, 1.6f * u);
        c.line(xm, yk, x1, yn, 1.6f * u);
    }
    if (an.integrated > -70 && an.integrated > lo && an.integrated < hi) {
        c.colour(th.text, 0.55f);
        c.hline(x, map(an.integrated), w);
    }

    // ---- the time axis: the first and the last measured moment (timecode in Timecode mode)
    c.colour(th.dim);
    c.textL(fonts.axis, String(bn::slotTime(wmFirst, measure, fps, start)), x, y1 + 10 * u);
    c.textR(fonts.axis, String(bn::slotTime(wmLast + 1, measure, fps, start)), x + w, y1 + 10 * u);

    // ---- the outlier markers (registered after the graph, so they win under the pointer)
    const double n = (double)(wmLast - wmFirst + 1);
    for (size_t k = 0; k < wmOut.size(); k++) {
        const auto& o = wmOut[k];
        const float mx = x + w * (float)((o.firstSlot - wmFirst) / n);
        const float mxe = x + w * (float)((o.lastSlot + 1 - wmFirst) / n);
        const float my = y + 2 * u + (o.kind == bn::OutlierKind::truePeak ? 0 : 9 * u);
        const int id = hMarker0 + (int)k;
        if (hover == id) {  // the run it marks, shaded
            c.colour(markerColour(th, o.kind), 0.18f);
            c.rect(mx, y, juce::jmax(c.hair, mxe - mx), h);
        }
        c.colour(markerColour(th, o.kind));
        c.polygon({mx - 4 * u, my, mx + 4 * u, my, mx, my + 6 * u});
        addHit(id, mx - 5 * u, my - 1 * u, 10 * u, 8 * u);
    }

    // ---- crosshair: the time and the loudness of the column under the pointer
    if (hover == hHistory && listOpen == 0) {
        const int k = juce::jlimit(0, N - 1, (int)std::floor((mousePos.x - x) / cw));
        const float xm = x + (k + 0.5f) * cw;
        c.colour(th.text, 0.35f);
        c.vline(xm, y, h);
        const long long slot = wmFirst + (long long)std::floor((k + 0.5) * n / N);
        const String when(bn::slotTime(slot, measure, fps, start));
        const double L = wmCols[(size_t)k].lufs;
        const bool has = L > -70;
        const String val = has ? String(bn::fixed1(L)) + " LUFS" : String("--");
        if (has && L > lo && L < hi) {
            c.colour(th.loudness(L, tg.lufs, colourTol));
            c.disc(xm, map(L), 3 * u);
        }
        const float bw = juce::jmax(bn::Canvas::width(fonts.valueTiny, val), bn::Canvas::width(fonts.tiny, when)) +
                         14 * u,
                    bh = 30 * u;
        float bx = xm + 8 * u;
        if (bx + bw > x + w)
            bx = xm - 8 * u - bw;
        const float by = y + 20 * u;
        c.colour(th.panel2);
        c.box(bx, by, bw, bh, 6 * u);
        c.colour(th.line);
        c.frame(bx, by, bw, bh, 6 * u);
        c.colour(th.muted);
        c.textL(fonts.tiny, when, bx + 7 * u, by + 9 * u);
        c.colour(has ? th.text : th.dim);
        c.textL(fonts.valueTiny, val, bx + 7 * u, by + 21 * u);
    }
}

// =====================================================================================================================
//  Status line
// =====================================================================================================================

// One sentence for the parts in this file; an empty string hands the pointer back to drawStatus().
String BinocularEditor::loudnessStatus(int hv) const {
    const int measure = (int)std::floor(proc.get(bn::pMeasure) + 0.5);
    const int fps = juce::jlimit(0, 5, (int)std::floor(proc.get(bn::pFps) + 0.5));
    const int start = juce::jlimit(0, 2, (int)std::floor(proc.get(bn::pTcStart) + 0.5));
    if (hv == hShowSpec)
        return "Spec: shows or hides the spec check, the target's values next to the measured ones.";
    if (hv == hSpecPanel)
        return "Spec check: green meets the target, amber is a warning or advice, red is outside the spec.";
    if (hv >= hSpecRow0 && hv < hSpecRow0 + (int)lastSpec.rows.size()) {
        const auto& r = lastSpec.rows[(size_t)(hv - hSpecRow0)];
        return String::fromUTF8((r.label + ": " + bn::lightName(r.light) + ", " + r.note + ". Target " + r.want +
                                 ", measured " + r.got + ".")
                                    .c_str());
    }
    if (hv == hReport)
        return "Report: saves this mix's loudness report as a PDF, the values as CSV, or the timeline as CSV.";
    if (hv == hHistory && proc.get(bn::pWholeMix) >= 0.5)
        return "Whole mix: everything measured, start on the left. Red marks true peak overs, amber loud moments.";
    if (hv >= hMarker0 && hv < hMarker0 + (int)wmOut.size()) {
        const auto& o = wmOut[(size_t)(hv - hMarker0)];
        const bool tp = o.kind == bn::OutlierKind::truePeak;
        return String(kindText(o.kind)) + ": " + bn::slotTime(o.firstSlot, measure, fps, start) +
               String::fromUTF8(" \xe2\x80\x93 ") + bn::slotTime(o.lastSlot + 1, measure, fps, start) + " (" +
               String((o.lastSlot + 1 - o.firstSlot) / 10.0, 1) + " s), up to " + bn::fixed1(o.worst) +
               (tp ? " dBTP." : " LUFS.") +
               (o.kind == bn::OutlierKind::loud
                    ? " More than " + String((int)bn::kLoudOutlierLu) + " LU above the integrated loudness."
                    : String());
    }
    return {};
}

// =====================================================================================================================
//  Report
// =====================================================================================================================

// what the report says about where the measurement comes from
bn::ReportInfo BinocularEditor::reportInfo() const {
    bn::ReportInfo info;
    const String track = proc.getTrackName().trim();
    info.mixName = track.isNotEmpty() ? track.toStdString() : std::string("Binocular");
    info.dateTime = juce::Time::getCurrentTime().formatted("%Y-%m-%d %H:%M").toStdString();
    info.version = JucePlugin_VersionString;
    info.host = juce::PluginHostType().getHostDescription();
    info.measureMode = (int)std::floor(proc.get(bn::pMeasure) + 0.5);
    info.fps = juce::jlimit(0, 5, (int)std::floor(proc.get(bn::pFps) + 0.5));
    info.startHour = juce::jlimit(0, 2, (int)std::floor(proc.get(bn::pTcStart) + 0.5));
    info.colorblind = proc.get(bn::pColors) >= 0.5;
    return info;
}

// The Report button's menu. Nothing measured yet: the entries are there but greyed out, so one sees what will come.
void BinocularEditor::reportMenu() {
    const bool has = an.lastSlot >= an.firstSlot;
    const String dots = String::fromUTF8(" \xe2\x80\xa6");
    juce::PopupMenu m;
    m.addSectionHeader(has ? "Loudness report of this mix" : "Loudness report: nothing measured yet");
    m.addItem(1, "Save report as PDF" + dots, has);
    m.addItem(2, "Save values as CSV" + dots, has);
    m.addItem(3, "Save timeline as CSV (one row per second)" + dots, has);
    juce::Component::SafePointer<BinocularEditor> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [safe](int cmd) {
        if (safe != nullptr && cmd >= 1 && cmd <= 3)
            safe->saveReport(cmd);
    });
}

// The report is made at the click, so it holds the values of that moment, then the user picks where it goes (the
// desktop and the mix name are suggested). Opening the file afterwards was left out: the user just chose where it is.
void BinocularEditor::saveReport(int kind) {
    const bn::ReportInfo info = reportInfo();
    const bn::Target& tg = bn::targetAt(proc.get(bn::pTarget));
    auto data = std::make_shared<std::string>(kind == 1   ? bn::reportPdf(an, tg, info)
                                              : kind == 2 ? bn::reportCsv(an, tg, info)
                                                          : bn::timelineCsv(an, info));
    const String stem(bn::reportFileStem(info.mixName));
    const String name = stem + (kind == 1   ? " loudness report.pdf"
                                : kind == 2 ? " loudness.csv"
                                            : " loudness timeline.csv");
    juce::File dir = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);
    if (!dir.isDirectory())
        dir = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser>("Binocular: save the loudness report", dir.getChildFile(name),
                                                  kind == 1 ? "*.pdf" : "*.csv");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [data](const juce::FileChooser& fc) {
                             const juce::File f = fc.getResult();
                             if (f == juce::File())
                                 return;
                             if (!f.replaceWithData(data->data(), data->size())) {
                                 bn::logError(bn::LogKind::error, "report",
                                              "the loudness report could not be saved to " +
                                                  f.getFullPathName().toStdString());
                                 juce::NativeMessageBox::showForOptionsAsync(
                                     juce::MessageBoxOptions::makeOptionsOk(
                                         juce::MessageBoxIconType::WarningIcon, "Binocular",
                                         "The report could not be saved to " + f.getFullPathName() + "."),
                                     [](int) {});
                             }
                         });
}
