// =====================================================================================================================
//  Binocular - Report.h
//
//  The loudness report of one mix: as a PDF page for the delivery folder, as a CSV row for a spreadsheet, and the
//  timeline as a CSV with one row per second. Plain C++, no JUCE: the window saves what these functions return, the
//  tests check it.
//
//  Why (2026-12-16, Bernd's wish: "loudness report as PDF and CSV: integrated, LRA, true peak, dialog level, per mix"):
//  a delivery often needs a written loudness record next to the files, and students need one for their hand-in.
//  "Per mix" is one Binocular instance: every report holds one measurement, so a project with several mixes (stems,
//  versions) gets one report per mix, named after its track. A combined report of all instances was rejected: plug-in
//  instances do not see each other, and a shared file between them would be fragile.
//
//  The PDF is written by hand (PDF 1.4, the standard fonts Helvetica and Helvetica-Bold, which every PDF reader has).
//  A PDF library was rejected: JUCE has none, and an extra library for one page of text and lines is not worth its
//  weight and licence questions. Embedding the plug-in's own fonts was rejected for now: it needs a font subsetter.
// =====================================================================================================================

#pragma once

#include <string>
#include "Analyzer.h"
#include "Targets.h"

namespace bn {

// what the report says about where the measurement comes from (the analyzer has the values themselves)
struct ReportInfo {
    std::string mixName = "Binocular";  // the DAW track name, if the host tells it
    std::string dateTime;               // when the report was made, e.g. "2026-12-16 21:48"
    std::string version = "0.0.0";      // Binocular's version
    std::string host;                   // the DAW
    int measureMode = 1;                // 0 always, 1 while playing, 2 by timecode (slots are the DAW position then)
    int fps = 2;                        // timecode rate index (see Params.h)
    int startHour = 0;                  // timecode start index: 00, 01 or 10 hours
    bool colorblind = false;            // the colorblind-safe colors, as in the window
};

std::string reportCsv(const Analyzer& an, const Target& tg, const ReportInfo& info);  // header + one row
std::string timelineCsv(const Analyzer& an, const ReportInfo& info);                  // one row per second
std::string reportPdf(const Analyzer& an, const Target& tg, const ReportInfo& info);  // the whole PDF file

// a file name for the report from the mix name: only letters, digits, space, - and _ ("Dialog 2.0 / v3" -> "Dialog 2
// 0 v3"); "Binocular" when nothing is left
std::string reportFileStem(const std::string& mixName);

// ---- shared by the CSV and the PDF
const char* measureName(int measureMode);    // "Always", "Playback", "Timecode"
const char* formatName(const Analyzer& an);  // the track's format
int dialogPercent(const Analyzer& an);       // how much of the measurement is dialog, rounded

}  // namespace bn
