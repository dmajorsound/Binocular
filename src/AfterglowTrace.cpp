// =====================================================================================================================
//  Binocular - AfterglowTrace.cpp
//
//  The fading image and the fast line drawing (see AfterglowTrace.h).
// =====================================================================================================================

#include "AfterglowTrace.h"

namespace bn {

void AfterglowTrace::prepare(int pixels, juce::uint32 groundColour) {
    if (picture.isValid() && picture.getWidth() == pixels && ground == groundColour)
        return;
    picture = juce::Image(juce::Image::ARGB, pixels, pixels, false, juce::SoftwareImageType());
    picture.clear(picture.getBounds(), Theme::colour(groundColour));
    ground = groundColour;
}

void AfterglowTrace::fade(juce::Graphics& onImage, double kept, double seconds) const {
    onImage.setColour(Theme::colour(ground, (float)(1 - std::pow(kept, seconds * 30))));
    onImage.fillAll();
}

// one pixel, covered 0 .. 1
void AfterglowTrace::Pen::plot(int x, int y, float coverage) {
    if (x < 0 || y < 0 || x >= pixels.width || y >= pixels.height || coverage <= 0.0f)
        return;
    const float alpha = juce::jlimit(0.0f, 1.0f, colour.getFloatAlpha() * coverage);
    ((juce::PixelARGB*)pixels.getPixelPointer(x, y))->blend(colour.withAlpha(alpha).getPixelARGB());
}

void AfterglowTrace::Pen::line(double x1, double y1, double x2, double y2) {
    // always walk along the longer direction, from left to right (steep lines with x and y swapped)
    const bool steep = std::fabs(y2 - y1) > std::fabs(x2 - x1);
    if (steep) {
        std::swap(x1, y1);
        std::swap(x2, y2);
    }
    if (x1 > x2) {
        std::swap(x1, x2);
        std::swap(y1, y2);
    }
    const double dx = x2 - x1, slope = dx == 0.0 ? 1.0 : (y2 - y1) / dx;
    const int first = (int)std::floor(x1 + 0.5), last = (int)std::floor(x2 + 0.5);

    // every step covers two pixels, each by how close the line passes
    double y = y1 + slope * (first - x1);
    for (int x = first; x <= last; x++, y += slope) {
        const int row = (int)std::floor(y);
        const float below = (float)(y - row);
        if (steep) {
            plot(row, x, 1.0f - below);
            plot(row + 1, x, below);
        } else {
            plot(x, row, 1.0f - below);
            plot(x, row + 1, below);
        }
    }
}

}  // namespace bn
