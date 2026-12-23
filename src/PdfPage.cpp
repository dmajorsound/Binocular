// =====================================================================================================================
//  Binocular - PdfPage.cpp
//
//  The PDF page and file (see PdfPage.h).
// =====================================================================================================================

#include "PdfPage.h"

#include <cstdio>
#include <sstream>

namespace bn {

namespace {

// Helvetica's character widths (1/1000 of the font size, from the standard Adobe metrics) for ASCII 32..126. Only
// used to right-align and wrap text, so the bold face uses them too, a little wider.
const short kHelvetica[95] = {278,  278, 355, 556, 556, 889, 667, 191, 333, 333, 389, 584, 278, 333, 278, 278,
                              556,  556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,
                              1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,
                              667,  778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,
                              333,  556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,
                              556,  556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584};

// UTF-8 to the PDF's WinAnsi encoding (the standard fonts use it). Latin-1 maps one to one; the few other signs the
// report uses are mapped by hand; anything else becomes "?". Then ( ) and \ are escaped for a PDF string.
std::string winAnsi(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        unsigned cp = c;
        int len = 1;
        if (c >= 0xF0 && i + 3 < s.size()) {
            cp = ((c & 7u) << 18) | ((s[i + 1] & 63u) << 12) | ((s[i + 2] & 63u) << 6) | (s[i + 3] & 63u);
            len = 4;
        } else if (c >= 0xE0 && i + 2 < s.size()) {
            cp = ((c & 15u) << 12) | ((s[i + 1] & 63u) << 6) | (s[i + 2] & 63u);
            len = 3;
        } else if (c >= 0xC0 && i + 1 < s.size()) {
            cp = ((c & 31u) << 6) | (s[i + 1] & 63u);
            len = 2;
        }
        i += (size_t)len;
        unsigned char b;
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF))
            b = (unsigned char)cp;
        else if (cp == 0x2013)
            b = 0x96;  // en dash
        else if (cp == 0x2014)
            b = 0x97;  // em dash
        else if (cp == 0x2026)
            b = 0x85;  // ellipsis
        else if (cp == 0x2022)
            b = 0x95;  // bullet
        else
            b = '?';
        if (b == '(' || b == ')' || b == '\\')
            out += '\\';
        out += (char)b;
    }
    return out;
}

// a number as the PDF wants it
std::string number(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    return b;
}

// a color as the PDF wants it: red, green, blue as 0..1
std::string components(Rgb c) {
    return number(((c >> 16) & 255) / 255.0) + " " + number(((c >> 8) & 255) / 255.0) + " " + number((c & 255) / 255.0);
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
//  The page
// ---------------------------------------------------------------------------------------------------------------------

double PdfPage::textWidth(const std::string& s, double size, bool bold) {
    double w = 0;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0) == 0x80)
            continue;  // a UTF-8 continuation byte
        w += c >= 32 && c <= 126 ? kHelvetica[c - 32] : 556;
    }
    return w * size / 1000 * (bold ? 1.06 : 1.0);
}

void PdfPage::fill(Rgb c) {
    ops += components(c) + " rg\n";
}

void PdfPage::stroke(Rgb c) {
    ops += components(c) + " RG\n";
}

void PdfPage::text(double x, double y, double size, bool bold, Rgb c, const std::string& s) {
    fill(c);
    ops += "BT /" + std::string(bold ? "F2 " : "F1 ") + number(size) + " Tf " + number(x) + " " + number(H - y) +
           " Td (" + winAnsi(s) + ") Tj ET\n";
}

void PdfPage::textRight(double rx, double y, double size, bool bold, Rgb c, const std::string& s) {
    text(rx - textWidth(s, size, bold), y, size, bold, c, s);
}

void PdfPage::textCentred(double cx, double y, double size, bool bold, Rgb c, const std::string& s) {
    text(cx - textWidth(s, size, bold) / 2, y, size, bold, c, s);
}

void PdfPage::line(double x1, double y1, double x2, double y2, double w, Rgb c) {
    stroke(c);
    ops += number(w) + " w " + number(x1) + " " + number(H - y1) + " m " + number(x2) + " " + number(H - y2) + " l S\n";
}

void PdfPage::rect(double x, double y, double w, double h, Rgb c) {
    fill(c);
    ops += number(x) + " " + number(H - y - h) + " " + number(w) + " " + number(h) + " re f\n";
}

void PdfPage::frame(double x, double y, double w, double h, double lw, Rgb c) {
    stroke(c);
    ops += number(lw) + " w " + number(x) + " " + number(H - y - h) + " " + number(w) + " " + number(h) + " re S\n";
}

// a filled circle, from four Bezier curves
void PdfPage::disc(double cx, double cy, double r, Rgb c) {
    fill(c);
    const double k = 0.5523 * r, y = H - cy;
    ops += number(cx + r) + " " + number(y) + " m " + number(cx + r) + " " + number(y + k) + " " + number(cx + k) +
           " " + number(y + r) + " " + number(cx) + " " + number(y + r) + " c " + number(cx - k) + " " + number(y + r) +
           " " + number(cx - r) + " " + number(y + k) + " " + number(cx - r) + " " + number(y) + " c " +
           number(cx - r) + " " + number(y - k) + " " + number(cx - k) + " " + number(y - r) + " " + number(cx) + " " +
           number(y - r) + " c " + number(cx + k) + " " + number(y - r) + " " + number(cx + r) + " " + number(y - k) +
           " " + number(cx + r) + " " + number(y) + " c f\n";
}

void PdfPage::polygon(const std::vector<double>& p, Rgb c) {
    if (p.size() < 6)
        return;
    fill(c);
    ops += number(p[0]) + " " + number(H - p[1]) + " m ";
    for (size_t i = 2; i + 1 < p.size(); i += 2)
        ops += number(p[i]) + " " + number(H - p[i + 1]) + " l ";
    ops += "h f\n";
}

double PdfPage::wrapped(double x, double y, double w, double size, Rgb c, const std::string& s, double lead) {
    std::string lineText, word;
    std::istringstream in(s);
    while (in >> word) {
        const std::string t = lineText.empty() ? word : lineText + " " + word;
        if (!lineText.empty() && textWidth(t, size, false) > w) {
            text(x, y, size, false, c, lineText);
            y += lead;
            lineText = word;
        } else
            lineText = t;
    }
    if (!lineText.empty()) {
        text(x, y, size, false, c, lineText);
        y += lead;
    }
    return y;
}

// ---------------------------------------------------------------------------------------------------------------------
//  The file
// ---------------------------------------------------------------------------------------------------------------------

// Around the pages: catalog, page tree, the two fonts, one page and one content stream per page, the info
// dictionary, the cross-reference table and the trailer
std::string writePdf(const std::vector<PdfPage>& pages, const std::string& title) {
    std::string out = "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
    std::vector<size_t> offsets;
    auto obj = [&](const std::string& body) {
        offsets.push_back(out.size());
        out += std::to_string(offsets.size()) + " 0 obj\n" + body + "\nendobj\n";
    };
    const int np = (int)pages.size();
    // 1 catalog, 2 pages, 3 and 4 fonts, 5 info, then page k at 6 + 2k, its content at 7 + 2k
    obj("<< /Type /Catalog /Pages 2 0 R >>");
    std::string kids;
    for (int k = 0; k < np; k++)
        kids += std::to_string(6 + 2 * k) + " 0 R ";
    obj("<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(np) + " >>");
    obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
    obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");
    obj("<< /Title (" + winAnsi(title) + ") /Producer (Binocular by dmajorsound) >>");
    for (int k = 0; k < np; k++) {
        obj("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> "
            "/Contents " +
            std::to_string(7 + 2 * k) + " 0 R >>");
        obj("<< /Length " + std::to_string(pages[(size_t)k].content().size()) + " >>\nstream\n" +
            pages[(size_t)k].content() + "endstream");
    }
    const size_t xref = out.size();
    out += "xref\n0 " + std::to_string(offsets.size() + 1) + "\n0000000000 65535 f \n";
    for (size_t o : offsets) {
        char b[24];
        std::snprintf(b, sizeof b, "%010zu 00000 n \n", o);
        out += b;
    }
    out += "trailer\n<< /Size " + std::to_string(offsets.size() + 1) + " /Root 1 0 R /Info 5 0 R >>\nstartxref\n" +
           std::to_string(xref) + "\n%%EOF\n";
    return out;
}

}  // namespace bn
