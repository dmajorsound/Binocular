// =====================================================================================================================
//  Binocular - EditorStatus.cpp
//
//  The status line, above the footer: one sentence about whatever is under the pointer. Without a pointer, what the
//  meter is doing right now (measuring, paused, waiting for playback).
//
//  Each part of the window has a function of its own that knows the sentences for its areas and returns an empty text
//  for any other area.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"
#include "ErrorLog.h"
#include "UpdateCheck.h"

using bn::Canvas;
using juce::String;

void BinocularEditor::drawStatus(Canvas& c) {
    String text;
    for (const auto part : {&BinocularEditor::headerHelp, &BinocularEditor::stripHelp, &BinocularEditor::bandsHelp,
                            &BinocularEditor::scopesHelp, &BinocularEditor::controlsHelp, &BinocularEditor::listHelp,
                            &BinocularEditor::loudnessBarHelp, &BinocularEditor::loudnessHelp,
                            &BinocularEditor::settingsHelp, &BinocularEditor::footerHelp}) {
        text = (this->*part)(hover);
        if (text.isNotEmpty())
            break;
    }

    c.colour(th.text);
    if (text.isEmpty()) {
        if (showsPolarityWarning())
            c.colour(th.red);
        text = idleText();
    }
    c.textL(fonts.small, text, ux(16), uy(483 + ex));
}

// nothing under the pointer, and nothing more important to say than that one side is flipped
bool BinocularEditor::showsPolarityWarning() const {
    return !paused() && page() != Page::loudness && an.offsetFound && an.polarity < 0;
}

// nothing under the pointer: what the meter is doing, or what the page shows
String BinocularEditor::idleText() const {
    if (paused())
        return proc.isOn(bn::pFreeze) ? "Off: the display holds still. Move over it to read it, switch on to go on."
                                      : "Held: the DAW has stopped. The picture stays until it plays again.";
    if (page() == Page::loudness) {
        static const char* const modes[3] = {
            "Always: measures everything that comes in, also when the DAW stands still.",
            "Playback: measures while the DAW plays and pauses when it stops.",
            "Timecode: only what plays is measured, by its position in the DAW. Playing a part again replaces it."};
        return modes[juce::jlimit(0, 2, proc.choice(bn::pMeasure))];
    }
    if (showsPolarityWarning())
        return "Polarity flipped: the two sides work against each other. Flip the phase of one side.";
    if ((an.levelL > -100) != (an.levelR > -100))
        return "Only one side carries signal, so there is nothing to compare.";

    if (page() == Page::goniometer)
        return an.channels >= 6
                   ? String(an.channels == 8 ? "7.1" : "5.1") +
                         " vectorscope: the speakers around you, their levels as a shape, the trace shows where the "
                         "sound sits."
                   : String("Goniometer: the trace takes the color of the correlation. The bar below is the "
                            "correlation of the full signal.");
    if (page() == Page::monoLoss)
        return "Mono loss: 0 dB keeps its level in mono, -3 dB is two unrelated sides, deeper means the sides cancel.";
    return "+1 in phase, 0 unrelated, -1 out of phase (cancels in mono). Mint and blue hold up in mono, coral and red "
           "lose level.";
}

// =====================================================================================================================
//  Header, strip, panels, footer
// =====================================================================================================================

String BinocularEditor::headerHelp(int id) const {
    const bool surround = an.channels >= 6;  // 5.1 or 7.1
    switch (id) {
    case hPower:
        return paused()
                   ? "Off: the meter shows its last picture. Click to switch it on."
                   : "On: the meter runs. Off keeps the last picture to read it. The audio always passes untouched.";
    case hSurroundTag:
        return an.channels == 8
                   ? "7.1: Binocular found a 7.1 track and measures all eight channels. On a stereo track it measures "
                     "stereo."
               : surround ? "5.1: Binocular found a 5.1 track and measures all six channels. On a stereo track it "
                            "measures stereo."
                          : "Stereo: Binocular found a stereo track. On a 5.1 or 7.1 track it switches by itself.";
    case hTabCorr:
        return "Correlation: +1 in phase, 0 unrelated, -1 out of phase.";
    case hTabMono:
        return "Mono loss: how many dB each band drops when the two sides are summed to mono.";
    case hTabGonio:
        return surround ? "Goniometer: in 5.1 and 7.1 a vectorscope of all the speakers. Correlation stays below."
                        : "Goniometer: the stereo image as a trace. Correlation stays below.";
    case hTabLoud:
        return "Loudness: momentary, short-term, integrated, range and true peak, with a graph of the history.";
    case hSettings:
        return settingsOpen ? "Settings: click to close them." : "Settings: window size, look, colors, DAW transport.";
    case hHelp:
        return helpOpen ? "Help: click to close it." : "Help: a short guide and the manual.";
    case hTheme:
        return th.look == 2 ? "Dark room. Click for the standard look."
               : th.dark    ? "Dark mode. Click for light."
                            : "Light mode. Click for dark.";
    default:
        return {};
    }
}

String BinocularEditor::stripHelp(int id) const {
    switch (id) {
    case hStrip0:
        return String(shown.cinema ? "Momentary: the Leq(m) of the last 400 ms."
                                   : "Momentary: the loudness of the last 400 ms.") +
               " Click for the loudness page. R starts a new measurement.";
    case hStrip0 + 1:
        return String(shown.cinema ? "Short-term: the Leq(m) of the last 3 seconds."
                                   : "Short-term: the loudness of the last 3 seconds.") +
               " Click for the loudness page.";
    case hStrip0 + 2:
        if (shown.cinema)
            return "Overall: the Leq(m) of everything measured since the last reset, pauses included (ISO 21727). R "
                   "starts "
                   "a new measurement.";
        return "Integrated: everything measured since the last reset" +
               String(an.channels >= 6 ? " (all of the 5.1, surrounds +1.5 dB, no LFE)" : "") +
               ", with the EBU R128 gates. R starts a new measurement.";
    case hVerdict:
        return verdict.loudness.sentence + " Click for the loudness page, where the target is chosen.";
    case hSpecLight: {
        const auto light = spec.overall;
        return String("Spec check: ") +
               (light == bn::Light::green   ? "everything meets the target."
                : light == bn::Light::amber ? "something to check (amber)."
                : light == bn::Light::red   ? "something is outside the target (red)."
                                            : "nothing measured yet.") +
               " Click for the spec check on the loudness page.";
    }
    case hPausedTag:
        return proc.isOn(bn::pFreeze)
                   ? "Paused: the meter holds its picture. Click (or P) to go on."
                   : "Held: the DAW has stopped, the picture stays until it plays again. Change it in the settings.";
    default:
        return {};
    }
}

// the settings and the help panel
String BinocularEditor::settingsHelp(int id) const {
    static const char* const anySize = " Dragging the corner gives any size between.";
    switch (id) {
    case hHelpPanel:
        return "Esc or the x closes the help.";
    case hHelpClose:
        return "Close the help.";
    case hManual:
        return "Read Manual: opens the Binocular manual on dmajorsound.com in your browser.";
    case hSettingsPanel:
        return "Esc or the x closes the settings.";
    case hSettingsClose:
        return "Close the settings.";
    case hSize0:
        return String("Small: 510 x 390, for a laptop next to the DAW (the smallest size).") + anySize;
    case hSize0 + 1:
        return String("Medium: 680 x 520, the standard size.") + anySize;
    case hSize0 + 2:
        return String("Large: 1020 x 780, readable from the mixing position.") + anySize;
    case hSize0 + 3:
        return String("XL: 1360 x 1040, for a large screen or a 4K monitor.") + anySize;
    case hLook0:
        return "Standard: the calm look, dark or light (the moon or sun in the header).";
    case hLook0 + 1:
        return "High contrast: black or white ground, full-strength text and colors. For bright rooms and projectors.";
    case hLook0 + 2:
        return "Dark room: always dark, soft gray text, muted colors. Never glares on a darkened stage.";
    case hColor0:
    case hColor0 + 1:
        return "Colors: Colorblind-safe uses a palette that stays apart with red-green color blindness.";
    case hStop0:
        return "When the DAW stops, the meter keeps running (the bands fall back to nothing).";
    case hStop0 + 1:
        return "When the DAW stops, the meter holds its last picture until the DAW plays again.";
    case hPlay0:
        return "When the DAW starts, the loudness measurement goes on where it was.";
    case hPlay0 + 1:
        return "When the DAW starts, a new loudness measurement begins (not in Timecode mode, which replaces by "
               "position).";
    case hBarToggleS:
        return "Short-term bar next to the graph: on or off.";
    case hBarToggleI:
        return "Integrated bar next to the graph: on or off. It shows how far the whole mix sits from the target line.";
    default:
        return {};
    }
}

String BinocularEditor::footerHelp(int id) const {
    if (id == hUpdate)
        return updateHelp();
    if (id != hLog)
        return {};
    const int severe = bn::logUnseenSevere();
    return (severe > 0 ? bn::counted(severe, "serious problem (a crash or a program error)",
                                     "serious problems (crashes or program errors)") +
                             " in the error log"
                       : "Error log: " + bn::counted(bn::logCount(), "entry", "entries")) +
           ". Click to export it or send it to support@dmajorsound.com.";
}

// the update note: what a click does right now
String BinocularEditor::updateHelp() const {
    const String name = "Binocular " + bn::versionText(bn::updateNewerVersion());
    switch (bn::updateDownloadState()) {
    case bn::DownloadState::running:
        return name + " is coming from GitHub into your download folder.";
    case bn::DownloadState::done:
        return name + " is in your download folder. Click to install it (quit your DAW before you click Install). "
                      "Right-click for more.";
    case bn::DownloadState::failed: {
        const auto why = [] {
            switch (bn::updateDownloadError()) {
            case bn::DownloadError::noConnection:
                return "no connection";
            case bn::DownloadError::serverError:
                return "GitHub answered with an error";
            case bn::DownloadError::stalled:
                return "nothing came for 30 seconds";
            case bn::DownloadError::incomplete:
                return "it arrived incomplete";
            case bn::DownloadError::cannotWrite:
                return "the download folder cannot be written to";
            case bn::DownloadError::none:
                break;
            }
            return "unknown";
        }();
        return name + " could not be downloaded (" + why +
               "). Click to try again, right-click to open the page instead.";
    }
    case bn::DownloadState::idle:
        break;
    }
    return name + (bn::updateAssetUrl().empty()
                       ? " is out. Click to open the download page."
                       : " is out. Click to download and install it. Right-click: download only, the download folder, "
                         "what's new.");
}

// =====================================================================================================================
//  Correlation, mono loss, goniometer
// =====================================================================================================================

String BinocularEditor::bandsHelp(int id) const {
    switch (id) {
    case hBandsArea:
        return hoverBand >= 0 ? hoveredBandText() : String();
    case hTotal:
        return "Total: the full signal, as on a classic correlation meter. Click clears the low.";
    case hRange:
        return "Range: how deep the mono loss scale reaches. Click for 24, 48 or 96 dB.";
    case hDmxCentre:
        return "Center into Lo and Ro. Drag up or down, Shift for fine steps, double-click for -3 dB.";
    case hDmxSurround:
        return "Ls into Lo and Rs into Ro. Drag up or down, Shift for fine steps, double-click for -3 dB.";
    case hDmxLfe:
        return "LFE into Lo and Ro. All the way down is off. Double-click: off.";
    default:
        return {};
    }
}

// the band under the pointer: its frequency range and its readings
String BinocularEditor::hoveredBandText() const {
    const auto b = (size_t)hoverBand;
    const auto edge = [&](int k) {
        return bn::frequency(an.lowHz * std::pow(an.highHz / an.lowHz, (double)k / an.bands));
    };
    const String band = bn::frequency(an.centerHz[b]) + " (" + edge(hoverBand) + " to " + edge(hoverBand + 1) + "): ";
    if (!an.hasSignal[b])
        return band + "nothing to compare in this band.";
    return band + bn::signedValue(an.corr[b]) + ", mono " + bn::oneDecimal(an.monoLoss[b]) + " dB, level " +
           bn::whole(an.level[b]) + " dB." + (proc.isOn(bn::pHold) ? " Click clears the lows." : "");
}

String BinocularEditor::scopesHelp(int id) const {
    const bool seven = an.channels == 8;
    switch (id) {
    case hGonio:
        return "Upright line: mono. Lying flat: out of phase. Round cloud: wide and unrelated. Leaning: one side "
               "louder.";
    case hBalance:
        return seven              ? "Left / right: L, Lss and Lrs against R, Rss and Rrs."
               : an.channels >= 6 ? "Left / right: L and Ls against R and Rs."
                                  : "Balance: how much louder one side is than the other.";
    case hWidth:
        return "Width: side against mid. Very low is mono, around 0 dB is very wide, above 0 dB the sides work against "
               "each other.";
    case hVector:
        return "Vectorscope: where the sound comes from. Blue shape: the level of each speaker. Trace: at the edge one "
               "speaker, in the middle all.";
    case hFrontRear:
        return seven ? "Front / rear: L, C and R against the four surrounds."
                     : "Front / rear: L, C and R against Ls and Rs.";
    default:
        return {};
    }
}

String BinocularEditor::controlsHelp(int id) const {
    switch (id) {
    case hBands:
        return selectivityActive()
                   ? "Selectivity (Alt-drag): higher makes each band narrower and sharper, lower blends neighbors."
                   : "Bands: how many frequency bands the meter splits the signal into. Alt-drag sets the selectivity.";
    case hAveraging:
        return "Averaging: mids and highs need at least 0.1 s, the bass about 0.3 s.";
    case hOffset:
        return "Offset: the time shift between the two sides, found across the spectrum. Info only, the audio is not "
               "moved.";
    case hReference:
        return reference.isOn() ? "Reference: click to clear the line."
                                : "Reference: keeps the current curve as a line, to compare before and after.";
    case hHold:
        return "Hold lows: keeps the lowest reading of each band for 3 s. Shift-click holds until you click the "
               "display.";
    case hResetPlugin:
        return "Reset plugin: every setting back to its default, holds, reference and loudness cleared.";
    case hControlsToggle:
        return controlsShown() ? "Hide the controls: more room for the display. Key: C." : "Show the controls. Key: C.";
    default:
        return {};
    }
}

// =====================================================================================================================
//  Lists and the loudness page
// =====================================================================================================================

// a drop-down box, or an entry of its open list
String BinocularEditor::listHelp(int id) const {
    const bool isEntry = id >= hListItem0 && id < hListItem0 + kListItems;
    switch (isEntry ? listOpen : listOf(id)) {
    case List::span:
        return "History: how much time the graph shows, from 1 minute up to 5 hours, or the whole mix with its "
               "outliers.";
    case List::measure:
        return "Measure: Always (everything that comes in), Playback (only while the DAW plays) or Timecode (by DAW "
               "position).";
    case List::target:
        if (isEntry)
            return String::fromUTF8(bn::kTargets[bn::kTargetOrder[id - hListItem0]].note);
        return String(target().name) + ": " + String::fromUTF8(target().note) +
               (target().dialog ? ". Dialog found by Binocular; for delivery, check with Dolby's meter." : ".");
    case List::timecode:
        return "Timecode: the DAW position at the chosen frame rate, plus a start hour. Click to set them.";
    case List::downmix:
        return "Downmix: how Lo/Ro are made. ITU-R BS.775: C and surrounds -3 dB, no LFE. Modern: also LFE at -10 dB. "
               "Manual: own gains.";
    case List::meterOrder:
        return "Meter order: ITU (L R C LFE Ls Rs) or film (L C R Ls Rs LFE). Only the order on screen changes.";
    case List::none:
        break;
    }
    return {};
}

// the buttons in the bar of the loudness page
String BinocularEditor::loudnessBarHelp(int id) const {
    switch (id) {
    case hLoudReset:
        return "Reset: starts a new loudness measurement. Momentary, short-term, integrated, range, true peak and "
               "history.";
    case hReport:
        return "Report: saves this mix's loudness report as a PDF, the values as CSV, or the timeline as CSV.";
    case hShowSpec:
        return "Spec: shows or hides the spec check, the target's values next to the measured ones.";
    case hShowGraph:
        return "Graph: shows or hides the loudness history.";
    case hShowMeters:
        return "Meters: shows or hides the loudness meters (M, S) and the true peak meters.";
    default:
        return {};
    }
}

// the numbers, the spec check, the graph and the meters
String BinocularEditor::loudnessHelp(int id) const {
    if (id >= hSpecRow0 && id < hSpecRow0 + (int)spec.rows.size()) {
        const auto& row = spec.rows[(size_t)(id - hSpecRow0)];
        const std::string text = row.label + ": " + bn::lightName(row.light) + ", " + row.note + ". Target " +
                                 row.want + ", measured " + row.got + ".";
        return String::fromUTF8(text.c_str());
    }
    if (id >= hMarker0 && id < hMarker0 + (int)wholeMix.outliers.size())
        return outlierText(wholeMix.outliers[(size_t)(id - hMarker0)]);

    switch (id) {
    // ---- numbers
    case hReading0 + 3:
        return String(shown.cinema ? "Dialog: the Leq(m)" : "Dialog: the loudness") +
               " of the parts Binocular hears as dialog, and their share. Its own detector, close "
               "to Dolby's, not the same.";
    case hReading0 + 4:
        return verdict.range.sentence +
               " How far the quiet and loud parts lie apart (EBU Tech 3342, 10th to 95th percentile).";
    case hReading0 + 5:
        return verdict.truePeak.sentence + " The highest peak, also between the samples (ITU-R BS.1770).";
    case hReading0 + 6:
        return "Measured: how long this measurement has run. Reset starts a new one.";
    case hMaxMomentary:
        return "Momentary max: the loudest 400 ms since the last reset.";
    case hMaxShort:
        return "Short-term max: the loudest 3 seconds since the last reset. Some specs limit it, e.g. for commercials.";

    // ---- spec check and graph
    case hSpecPanel:
        return "Spec check: green meets the target, amber is a warning or advice, red is outside the spec.";
    case hHistory:
        return proc.isOn(bn::pWholeMix)
                   ? "Whole mix: everything measured, start on the left. Red marks true peak overs, amber loud moments."
                   : String(shown.cinema ? "History: Leq(m) over time, amber above the limit,"
                                         : "History: loudness over time,") +
                         " now on the right. Mouse wheel zooms the scale, Shift-wheel the time "
                         "span.";
    case hLoudScale:
        return shown.cinema ? "Leq(m) scale: mouse wheel zooms (12 to 48 dB around the limit). Double-click: 32 dB."
                            : "Loudness scale: mouse wheel zooms (12 to 48 LU around the target). Double-click: 32 LU.";

    // ---- meters
    case hReading0:
        return String(shown.cinema ? "Momentary: the Leq(m) of the last 400 ms."
                                   : "Momentary: the loudness of the last 400 ms.") +
               " The M meter next to the graph shows it too.";
    case hReading0 + 1:
        return String(shown.cinema ? "Short-term: the Leq(m) of the last 3 seconds."
                                   : "Short-term: the loudness of the last 3 seconds.") +
               " The S meter next to the graph shows it too.";
    case hBarI:
        return String(shown.cinema ? "Overall Leq(m)" : "Integrated") +
               ": everything measured since the last reset, on the same scale as M and S. Hide it in the settings.";
    case hPeaks:
        return an.channels == 8 ? "Peak meters: the eight channels in dBFS, true peak. Red is above the target's limit."
               : an.channels == 6
                   ? "Peak meters: the six channels in dBFS, true peak. Red is above the target's limit."
                   : "Peak meters: left and right in dBFS, true peak (also between the samples). Red is above the "
                     "target's limit.";
    default:
        return {};
    }
}
