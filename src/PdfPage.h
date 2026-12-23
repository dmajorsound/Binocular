// =====================================================================================================================
//  Binocular - PdfPage.h
//
//  A page of text, lines and shapes, and the PDF file around it, written as PDF 1.4 by hand (why no library: Report.h).
//  Plain C++, no JUCE.
// =====================================================================================================================

#pragma once

#include <string>
#include <vector>

namespace bn {

// a color as 0xRRGGBB
using Rgb = unsigned;

// One A4 page (595 x 842 points). Positions are given from the top left, as on screen; the page turns them into the
// PDF's bottom-left coordinates. Text positions are the baseline.
class PdfPage {
public:
    static constexpr double W = 595, H = 842;

    void text(double x, double y, double size, bool bold, Rgb c, const std::string& s);
    void textRight(double rx, double y, double size, bool bold, Rgb c, const std::string& s);
    void textCentred(double cx, double y, double size, bool bold, Rgb c, const std::string& s);

    // word-wrapped text from x within width w; returns the y below the last line
    double wrapped(double x, double y, double w, double size, Rgb c, const std::string& s, double lead);

    void line(double x1, double y1, double x2, double y2, double width, Rgb c);
    void rect(double x, double y, double w, double h, Rgb c);
    void frame(double x, double y, double w, double h, double lineWidth, Rgb c);
    void disc(double cx, double cy, double r, Rgb c);
    void polygon(const std::vector<double>& p, Rgb c);  // filled; x, y pairs

    // the width of a text in points (an estimate for the non-ASCII signs)
    static double textWidth(const std::string& s, double size, bool bold);

    const std::string& content() const { return ops; }

private:
    void fill(Rgb c);
    void stroke(Rgb c);

    std::string ops;  // the drawing so far, as PDF operators
};

// the whole PDF file from its pages
std::string writePdf(const std::vector<PdfPage>& pages, const std::string& title);

}  // namespace bn
