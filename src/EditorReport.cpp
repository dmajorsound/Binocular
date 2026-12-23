// =====================================================================================================================
//  Binocular - EditorReport.cpp
//
//  The Report button on the loudness page (2026-12-16, Bernd's wish): the loudness report of this mix as a PDF, the
//  values as CSV, the timeline as CSV. What is in the files: ReportPdf.cpp and Report.cpp; here is the menu, and where
//  the files go.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"
#include "ErrorLog.h"
#include "Report.h"

using juce::String;

// what the report says about where the measurement comes from
bn::ReportInfo BinocularEditor::reportInfo() const {
    bn::ReportInfo info;
    const String track = proc.getTrackName().trim();
    info.mixName = track.isNotEmpty() ? track.toStdString() : std::string("Binocular");
    info.dateTime = juce::Time::getCurrentTime().formatted("%Y-%m-%d %H:%M").toStdString();
    info.version = JucePlugin_VersionString;
    info.host = hostName();
    info.measureMode = proc.choice(bn::pMeasure);
    info.fps = frameRate();
    info.startHour = startHour();
    info.colorblind = proc.isOn(bn::pColors);
    return info;
}

// The Report button's menu. Nothing measured yet: the entries are there but greyed out, so one sees what will come.
void BinocularEditor::reportMenu() {
    const bool has = an.hasSlots();
    juce::PopupMenu m;
    m.addSectionHeader(has ? "Loudness report of this mix" : "Loudness report: nothing measured yet");
    m.addItem((int)ReportFile::pdf, "Save report as PDF " + bn::ellipsis(), has);
    m.addItem((int)ReportFile::values, "Save values as CSV " + bn::ellipsis(), has);
    m.addItem((int)ReportFile::timeline, "Save timeline as CSV (one row per second) " + bn::ellipsis(), has);
    juce::Component::SafePointer<BinocularEditor> safe(this);
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition(), [safe](int command) {
        if (safe != nullptr && command != 0)
            safe->saveReport((ReportFile)command);
    });
}

// The report is made at the click, so it holds the values of that moment, then the user picks where it goes (the
// desktop and the mix name are suggested). Opening the file afterwards was left out: the user just chose where it is.
void BinocularEditor::saveReport(ReportFile kind) {
    const bn::ReportInfo info = reportInfo();
    std::string content, ending;
    switch (kind) {
    case ReportFile::pdf:
        content = bn::reportPdf(an, target(), info);
        ending = " loudness report.pdf";
        break;
    case ReportFile::values:
        content = bn::reportCsv(an, target(), info);
        ending = " loudness.csv";
        break;
    case ReportFile::timeline:
        content = bn::timelineCsv(an, info);
        ending = " loudness timeline.csv";
        break;
    }

    const juce::File start = desktopFolder().getChildFile(String(bn::reportFileStem(info.mixName) + ending));
    chooser = std::make_unique<juce::FileChooser>("Binocular: save the loudness report", start,
                                                  "*" + start.getFileExtension());
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [content = std::move(content)](const juce::FileChooser& fc) {
                             const juce::File file = fc.getResult();
                             if (file == juce::File() || file.replaceWithData(content.data(), content.size()))
                                 return;
                             const String path = file.getFullPathName();
                             bn::logError(bn::LogKind::error, "report",
                                          "the loudness report could not be saved to " + path.toStdString());
                             showProblem("The report could not be saved to " + path + ".");
                         });
}
