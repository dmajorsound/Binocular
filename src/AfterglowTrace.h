// =====================================================================================================================
//  Binocular - AfterglowTrace.h
//
//  The picture of the goniometer and the vectorscope: a square image in screen pixels that fades a little every frame,
//  so a trace glows for a moment before it is gone. The lines are written straight into the pixels, because
//  juce::Graphics would be too slow for thousands of them per frame.
// =====================================================================================================================

#pragma once

#include "Look.h"

namespace bn {

class AfterglowTrace {
public:
    // Before each frame: a square of that many pixels on this ground color. Another size or color starts it empty.
    void prepare(int pixels, juce::uint32 groundColour);

    // Lets the old trace fade: `kept` of it is left after 1/30 second. The time counts, not the frames, so the glow
    // lasts equally long at any frame rate.
    void fade(juce::Graphics& onImage, double kept, double seconds) const;

    juce::Image& image() { return picture; }

    // a pen for thin lines in one color; it holds the pixels, so use it in a scope of its own
    class Pen {
    public:
        Pen(AfterglowTrace& trace, juce::Colour c)
            : pixels(trace.picture, juce::Image::BitmapData::readWrite), colour(c) {}

        // one anti-aliased line, one pixel wide (Xiaolin Wu)
        void line(double x1, double y1, double x2, double y2);

    private:
        void plot(int x, int y, float coverage);

        juce::Image::BitmapData pixels;
        juce::Colour colour;
    };

private:
    juce::Image picture;
    juce::uint32 ground = 0;
};

}  // namespace bn
