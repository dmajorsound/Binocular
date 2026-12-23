// =====================================================================================================================
//  Binocular - EditorInput.cpp
//
//  Mouse and keys: clicks, drags, the mouse wheel and the keyboard shortcuts. A click acts on the area under the
//  pointer, by its Hit id (PluginEditor.h); every area was registered while it was drawn.
// =====================================================================================================================

#include "PluginEditor.h"

#include "ErrorLog.h"
#include "UpdateCheck.h"

static const char* const kManualUrl = "https://dmajorsound.com/software/binocular/manual.html";

// ---- clicks

// Closes the open list. An entry under the click is chosen; a click on another list's box opens that one.
void BinocularEditor::clickOpenList(int id) {
    if (id >= hListItem0 && id < hListItem0 + kListItems)
        listPick(id - hListItem0);
    const List clicked = listOf(id);
    listOpen = clicked != listOpen ? clicked : List::none;
}

// A click acts on the id under the pointer. An open list takes the click first: nothing below it reacts.
void BinocularEditor::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    mousePos = e.position;
    const int id = hitAt(e.position);
    if (listOpen != List::none) {
        clickOpenList(id);
        repaint();
        return;
    }

    // right-click: only the two notes in the footer have a menu
    if (e.mods.isRightButtonDown()) {
        if (id == hUpdate)
            updateMenu();
        else if (id == hLog)
            logMenu();
        return;
    }

    listOpen = listOf(id);
    if (!clickSetting(id) && !clickKnob(id, e))
        clickAction(id, e.mods);
    repaint();
}

// Clicks that only set a parameter: a switch, or a choice. False: this id is none of them.
bool BinocularEditor::clickSetting(int id) {
    // ---- switches
    static constexpr struct {
        int id, parameter;
    } switches[] = {
        {hPower, bn::pFreeze},          {hControlsToggle, bn::pControls}, {hBarToggleS, bn::pMeterS},
        {hBarToggleI, bn::pMeterI},     {hShowSpec, bn::pShowSpec},       {hShowGraph, bn::pShowGraph},
        {hShowMeters, bn::pShowMeters},
    };

    for (const auto& s : switches)
        if (id == s.id) {
            proc.toggle(s.parameter);
            return true;
        }

    // ---- choices whose ids follow each other in the order of the values
    static constexpr struct {
        int firstId, count, parameter;
    } choices[] = {
        {hLook0, 3, bn::pLook}, {hColor0, 2, bn::pColors}, {hStop0, 2, bn::pOnStop}, {hPlay0, 2, bn::pOnPlay}};

    for (const auto& s : choices)
        if (id >= s.firstId && id < s.firstId + s.count) {
            proc.set(s.parameter, id - s.firstId);
            return true;
        }

    // ---- the pages: the tabs, and the readings, which lead to the loudness page
    switch (id) {
    case hTabCorr:
        showPage(Page::correlation);
        return true;
    case hTabMono:
        showPage(Page::monoLoss);
        return true;
    case hTabGonio:
        showPage(Page::goniometer);
        return true;
    case hTabLoud:
    case hStrip0:
    case hStrip0 + 1:
    case hStrip0 + 2:
    case hVerdict:
        showPage(Page::loudness);
        return true;
    case hSpecLight:
        // the lamp leads to the loudness page with its spec panel open
        showPage(Page::loudness);
        if (!proc.isOn(bn::pShowSpec))
            proc.set(bn::pShowSpec, 1);
        return true;
    default:
        return false;
    }
}

// Knobs and the manual downmix gains: drag to turn, double-click for the default (knobs: also Cmd/Ctrl-click). False:
// this id is none of them.
bool BinocularEditor::clickKnob(int id, const juce::MouseEvent& e) {
    const bool isKnob = id == hBands || id == hAveraging, isGain = id >= hDmxCentre && id <= hDmxLfe;
    if (!isKnob && !isGain)
        return false;
    if (id == hBands && e.mods.isAltDown())
        id = hSelectivity;  // Alt on the bands knob
    const int number = draggedParameter(id);
    if (isDoubleClick(id) || (isKnob && e.mods.isCommandDown())) {
        proc.setToDefault(number);
        dragId = 0;
        return true;
    }
    auto* parameter = proc.param(number);
    dragId = id;
    dragY = e.position.y;
    dragValue = isKnob ? knobFraction(id) : parameter->convertTo0to1((float)proc.get(number));
    parameter->beginChangeGesture();
    return true;
}

// Whether this click is the second of a double-click on the same area; remembers it for the next one.
// 350 ms for everything (2026-12-23: before, the knobs asked for 300 ms and everything else for 350).
bool BinocularEditor::isDoubleClick(int id) {
    const double now = juce::Time::getMillisecondCounterHiRes();
    const bool second = id == lastClickId && now - lastClickTime < 350;
    lastClickId = second ? 0 : id;  // a third click starts anew
    lastClickTime = now;
    return second;
}

// Everything else a click can do.
void BinocularEditor::clickAction(int id, juce::ModifierKeys mods) {
    switch (id) {
    // ---- header, panels
    case hTheme:
        // in the dark room the moon leads back to the standard look (the dark room is always dark)
        if (proc.choice(bn::pLook) == 2)
            proc.set(bn::pLook, 0);
        else
            proc.set(bn::pTheme, th.dark ? 1 : 0);
        break;
    case hHelp:
        helpOpen = !helpOpen;
        settingsOpen = false;
        break;
    case hHelpClose:
        helpOpen = false;
        break;
    case hManual:
        bn::openWebPage(kManualUrl);
        break;
    case hSettings:
        toggleSettings();
        break;
    case hSettingsClose:
        settingsOpen = false;
        break;
    case hSize0:
    case hSize0 + 1:
    case hSize0 + 2:
    case hSize0 + 3:
        chooseSize(id - hSize0);
        break;

    // ---- readings strip
    case hPausedTag:
        if (proc.isOn(bn::pFreeze))
            proc.set(bn::pFreeze, 0);  // "Paused": switch on again ("Held" ends when the DAW plays)
        break;

    // ---- correlation and mono loss
    case hBandsArea:
    case hTotal:
        an.clearLows = true;
        break;
    case hRange:
        proc.set(bn::pRange, (proc.choice(bn::pRange) + 1) % 3);
        break;
    case hReference:
        if (reference.isOn())
            reference.clear();
        else
            reference.capture(an);
        break;
    case hHold: {
        // click: off / 3 s; Shift-click: infinite hold. The held lows start again.
        const int hold = proc.choice(bn::pHold);
        proc.set(bn::pHold, mods.isShiftDown() ? (hold == 2 ? 1 : 2) : (hold > 0 ? 0 : 1));
        an.clearLows = true;
        break;
    }
    case hResetPlugin:
        resetPlugin();
        break;

    // ---- loudness page
    case hLoudReset:
        an.resetLoudness = true;
        break;
    case hReport:
        reportMenu();
        break;
    case hLoudScale:  // double-click: the standard zoom
        if (isDoubleClick(id))
            proc.setToDefault(bn::pLoudZoom);
        break;

    // ---- footer
    case hUpdate:
        updateClick();
        break;
    case hLog:
        logMenu();
        break;
    case hMark:
        // Alt-click on the mark: a test entry, to try the error log and its export (Alt-Shift-click: a serious one).
        // 2026-12-14, PR 1: without it the log and its menu could only be tried after a real error. Hidden on the
        // mark so it is never clicked by accident.
        if (mods.isAltDown() && mods.isShiftDown())
            bn::logError(bn::LogKind::bug, "test", "a serious test entry (Alt-Shift-click on the dmajorsound mark)");
        else if (mods.isAltDown())
            bn::logError(bn::LogKind::error, "test", "a test entry (Alt-click on the dmajorsound mark)");
        break;
    default:
        break;
    }
}

void BinocularEditor::toggleSettings() {
    settingsOpen = !settingsOpen;
    helpOpen = false;
}

// Every setting back to its default, except theme, look and page (2026-12-16: the look is the room's, like the theme;
// a reset in the dark room should not light up the screen); holds, reference and loudness cleared.
void BinocularEditor::resetPlugin() {
    for (const auto& info : bn::kParams)
        if (info.number != bn::pTheme && info.number != bn::pView && info.number != bn::pLook)
            proc.set(info.number, info.def);
    an.clearLows = true;
    an.resetLoudness = true;
    reference.clear();
}

// ---- dragging

// Dragging a knob or a downmix field: up raises, down lowers; with Shift ten times finer.
void BinocularEditor::mouseDrag(const juce::MouseEvent& e) {
    mousePos = e.position;
    if (!dragId)
        return;
    dragValue += (dragY - e.position.y) / (160 * usc) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    dragValue = juce::jlimit(0.0, 1.0, dragValue);
    dragY = e.position.y;

    auto* parameter = proc.param(draggedParameter(dragId));
    const bool isGain = dragId >= hDmxCentre && dragId <= hDmxLfe;
    const float value = isGain ? parameter->convertFrom0to1((float)dragValue)  // in the parameter's half-dB steps
                               : (float)knobValue(dragId, dragValue);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

// the end of a drag closes its gesture (one undo step in the host)
void BinocularEditor::mouseUp(const juce::MouseEvent& e) {
    mousePos = e.position;
    if (dragId)
        proc.param(draggedParameter(dragId))->endChangeGesture();
    dragId = 0;
}

// ---- mouse wheel

// The mouse wheel: over the loudness graph or its scale it zooms (Shift: the time span); over the bands and averaging
// knobs it turns them (Alt on bands: selectivity; Shift: finer).
void BinocularEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    const int id = hitAt(e.position);
    const int step = w.deltaY * (w.isReversed ? -1 : 1) > 0 ? 1 : -1;  // one notch up or down

    if (id == hHistory && e.mods.isShiftDown())
        proc.set(bn::pSpan, juce::jlimit(0, 6, proc.choice(bn::pSpan) - step));
    else if (id == hHistory || id == hLoudScale)
        proc.set(bn::pLoudZoom, juce::jlimit(0, 4, proc.choice(bn::pLoudZoom) - step));
    else if (id == hBands || id == hAveraging) {
        const int knobId = id == hBands && e.mods.isAltDown() ? (int)hSelectivity : id;
        const double size = knobId == hBands ? 1.0 / 9 : e.mods.isShiftDown() ? 0.005 : 0.03;
        proc.set(draggedParameter(knobId), knobValue(knobId, knobFraction(knobId) + step * size));
    }
}

// ---- keys

// Escape closes an open list, then the help or the settings panel. False: nothing was open.
bool BinocularEditor::closeTopmost() {
    if (listOpen != List::none)
        listOpen = List::none;
    else if (helpOpen || settingsOpen)
        helpOpen = settingsOpen = false;
    else
        return false;
    return true;
}

// Keys. Escape closes what is open. Plain letters and digits:
//   R  a new measurement (loudness reset, held lows cleared)     P  pause / go on (the power button)
//   C  show / hide the controls     S  the settings     1 .. 4  the pages
// Every other key, and every key with Cmd, Ctrl or Alt, goes on to the host.
// Why these keys (2026-12-16, Bernd's wish "reset and pause by key"): one key each, the first letter of what it does.
// Rejected: the space bar (it is the DAW's play key; Binocular must never take it) and keys with Cmd / Ctrl (those
// are the DAW's shortcuts: save, undo). The keys only reach Binocular while its window has the keyboard focus (after a
// click into it); then the DAW gets the rest as before.
bool BinocularEditor::keyPressed(const juce::KeyPress& k) {
    if (k == juce::KeyPress::escapeKey) {
        if (!closeTopmost())
            return false;
        repaint();
        return true;
    }

    const auto mods = k.getModifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false;
    const juce::juce_wchar key = juce::CharacterFunctions::toLowerCase(k.getTextCharacter());
    switch (key) {
    case 'r':
        an.resetLoudness = true;
        an.clearLows = true;
        break;
    case 'p':
        proc.toggle(bn::pFreeze);
        break;
    case 'c':
        proc.toggle(bn::pControls);
        break;
    case 's':
        toggleSettings();
        break;
    case '1':
    case '2':
    case '3':
    case '4':
        showPage((Page)(key - '1'));
        break;
    default:
        return false;
    }
    repaint();
    return true;
}
