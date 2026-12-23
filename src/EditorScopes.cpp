// =====================================================================================================================
//  Binocular - EditorScopes.cpp
//
//  The goniometer page: the stereo image as a trace, and on a 5.1 or 7.1 track the vectorscope instead (where in the
//  room the sound comes from). Left and right of both, two gauges.
// =====================================================================================================================

#include "PluginEditor.h"

#include "EditorText.h"
#include "Speakers.h"

using bn::Canvas;
using bn::Theme;
using juce::String;

namespace {

// A trace image as it is drawn: its size in screen pixels, the center and the radius of the scope inside it.
struct ScopeImage {
    int pixels;
    double centre, radius;

    // size: the side of the square in window pixels, margin: kept free around the circle for the labels
    ScopeImage(float size, float margin, float scale)
        : pixels(juce::jmax(8, (int)std::floor(size * scale))), centre(std::floor(pixels / 2.0)),
          radius(pixels / 2.0 - margin * scale) {}

    void circle(juce::Graphics& g, double r) const {
        g.drawEllipse((float)(centre - r), (float)(centre - r), (float)(2 * r), (float)(2 * r), 1.0f);
    }

    // a line between two points given from the center, x to the right and y up
    void line(juce::Graphics& g, double x1, double y1, double x2, double y2) const {
        g.drawLine((float)(centre + x1), (float)(centre - y1), (float)(centre + x2), (float)(centre - y2), 1.0f);
    }
};

}  // namespace

// Draws a trace image so that its center sits at (cx, cy).
void BinocularEditor::drawTrace(Canvas& c, bn::AfterglowTrace& trace, float cx, float cy) {
    const float scale = 1.0f / c.hair;
    const int pixels = trace.image().getWidth();
    const float half = (float)std::floor(pixels / 2.0) / scale, size = (float)pixels / scale;
    c.g.drawImage(trace.image(), juce::Rectangle<float>(cx - half, cy - half, size, size));
}

// =====================================================================================================================
//  Goniometer
// =====================================================================================================================

// The stereo trace in a square in the middle (mid up, side across, rotated 45 degrees as on a classic scope), balance
// on the left, width on the right.
void BinocularEditor::drawGoniometer(Canvas& c) {
    const float x = ux(16), w = fullWidth(), y = uy(dTop), h = dH * usc;
    const float size = std::floor((dH - 24) * usc);
    const float cx = std::floor(x + w / 2), cy = std::floor(y + h / 2);
    const float scale = 1.0f / c.hair;
    const ScopeImage scope(size, 8 * usc, scale);

    // ---- the scale under the trace, so a mono trace on the M axis stays visible
    gonio.trace.prepare(scope.pixels, th.panel);
    {
        juce::Graphics g(gonio.trace.image());
        if (!paused())
            gonio.trace.fade(g, 0.7, frameDt);
        const double r = scope.radius, d = r * 0.7071;
        g.setColour(Theme::colour(th.grid));
        scope.line(g, -r, 0, r, 0);
        scope.line(g, -d, d, d, -d);
        scope.line(g, d, d, -d, -d);
        g.setColour(Theme::colour(th.line));
        scope.circle(g, r);
        scope.circle(g, r / 2);
        scope.line(g, 0, r, 0, -r);
    }

    // ---- the samples since the last frame (at most 4096), from the last point of the previous frame on (no gaps)
    constexpr int kSize = bn::ScopeReadings::kGonioSize, kMask = kSize - 1;
    const int write = an.gonioWrite.load(std::memory_order_acquire);
    const int n = juce::jmin(4096, (write - gonio.read + kSize) & kMask) + 1;
    const int start = (write - n + kSize) & kMask;
    gonio.read = write;

    // automatic gain: follows the loudest point, falls back slowly, at most +40 dB
    double loudest = 0;
    for (int i = 0; i < n; i++) {
        const auto j = (size_t)((start + i) & kMask);
        const double sx = an.gonioX[j], sy = an.gonioY[j];
        loudest = juce::jmax(loudest, sx * sx + sy * sy);
    }
    gonio.peak = juce::jmax(std::sqrt(loudest), gonio.peak * std::pow(0.96, frameDt * 30));
    const double gain = juce::jmin(100.0, 0.9 / juce::jmax(gonio.peak, 1e-9));

    if (n > 1 && !paused()) {
        bn::AfterglowTrace::Pen pen(gonio.trace, Theme::colour(th.correlation(an.total), 0.85f));
        const auto point = [&](int i, int shift) {
            const auto j = (size_t)((start + i) & kMask);
            const double limit = scope.pixels - 2.0;
            return juce::Point<double>(
                juce::jlimit(0.0, limit, scope.centre + an.gonioX[j] * gain * scope.radius + shift),
                juce::jlimit(0.0, limit, scope.centre - an.gonioY[j] * gain * scope.radius));
        };
        // on a Retina screen a second time, one pixel to the right, so the trace stays as strong
        for (int shift = 0; shift < (scale >= 1.5f ? 2 : 1); shift++) {
            auto last = point(0, shift);
            for (int i = 1; i < n; i++) {
                const auto at = point(i, shift);
                pen.line(last.x, last.y, at.x, at.y);
                last = at;
            }
        }
    }
    drawTrace(c, gonio.trace, cx, cy);

    // ---- labels: mid (up), side (across), left and right on the diagonals
    const float r = (float)scope.radius / scale, d = r * 0.7071f;
    c.colour(th.dim);
    c.textC(fonts.label, "M", cx, cy - r - 9 * usc);
    c.textC(fonts.label, "L", cx - d - 8 * usc, cy - d - 6 * usc);
    c.textC(fonts.label, "R", cx + d + 9 * usc, cy - d - 6 * usc);
    c.textR(fonts.label, "+S", cx - r - 5 * usc, cy);
    c.textL(fonts.label, "-S", cx + r + 5 * usc, cy);
    const int gainDb = (int)std::floor(20 * std::log10(gain) + 0.5);
    c.textR(fonts.note, "Auto gain " + String(gainDb > 0 ? "+" : "") + String(gainDb) + " dB", x + w - 14 * usc,
            y + h - 14 * usc);
    addHit(hGonio, cx - size / 2, y, size, h);

    drawStereoGauges(c, cy - 30 * usc);
}

// balance and width of the stereo signal
void BinocularEditor::drawStereoGauges(Canvas& c, float y) {
    Gauge balance{hBalance, "Balance", "--", 0, "L", "R"};
    Gauge width{hWidth, "Width", "--", 0, "mono", "wide"};
    if (an.totalValid) {
        const double b = an.balanceDb;
        const String side = b > 0 ? "L" : "R";
        balance.value = std::fabs(b) < 0.25 ? String("Centered")
                        : std::fabs(b) > 60 ? side + " only"
                                            : side + " " + bn::oneDecimal(std::fabs(b)) + " dB";
        balance.position = b / 12;

        // the width bar runs from -40 to +6 dB, with a mark at 0 dB: side as loud as mid
        width.value = "S/M " + bn::oneDecimal(juce::jmax(-60.0, an.widthDb)) + " dB";
        width.position = (an.widthDb + 40) / 46;
    }
    drawBalanceGauge(c, gaugeX(0), y, balance);
    drawLevelGauge(c, gaugeX(1), y, width, 40, 46);
}

// =====================================================================================================================
//  Vectorscope
// =====================================================================================================================

// 5.1 / 7.1 vectorscope: where the sound comes from.
// The speakers on a circle (their angles: Speakers.h), their levels as a shape, and the energy vector as a trace with
// afterglow. In the middle: the sound is spread over all speakers; at the edge: it comes from one speaker.
// 7.1 (2026-12-16, Bernd's wish): the same picture with seven speakers.
void BinocularEditor::drawVectorscope(Canvas& c) {
    const float x = ux(16), w = fullWidth(), y = uy(dTop), h = dH * usc;
    const float size = std::floor((dH - 24) * usc);
    const float cx = std::floor(x + w / 2), cy = std::floor(y + h / 2) + 4 * usc;
    const float scale = 1.0f / c.hair;
    const ScopeImage scope(size, 22 * usc, scale);
    const bn::SpeakerSet& speakers = bn::speakerSet(an.channels);

    // ---- the scale under the trace: rings and a line to every speaker
    vector.trace.prepare(scope.pixels, th.panel);
    {
        juce::Graphics g(vector.trace.image());
        if (!paused())
            vector.trace.fade(g, 0.82, frameDt);
        g.setColour(Theme::colour(th.grid));
        for (float f : {1.0f / 3, 2.0f / 3})
            scope.circle(g, scope.radius * f);
        for (int k = 0; k < speakers.onCircle; k++) {
            const float angle = (float)speakers.angles[speakers.circle[k]];
            scope.line(g, 0, 0, std::sin(angle) * scope.radius, std::cos(angle) * scope.radius);
        }
        g.setColour(Theme::colour(th.line));
        scope.circle(g, scope.radius);
    }

    // ---- the energy vectors since the last frame, joined by lines (silence breaks the line)
    constexpr int kSize = bn::ScopeReadings::kVecSize, kMask = kSize - 1;
    const int write = an.vecWrite.load(std::memory_order_acquire);
    const int n = juce::jmin(2048, (write - vector.read + kSize) & kMask);
    vector.read = write;
    if (n > 0 && !paused()) {
        bn::AfterglowTrace::Pen pen(vector.trace, Theme::colour(th.mint, 0.8f));
        juce::Point<double> sum, last;
        int count = 0;
        bool joined = false;
        for (int i = 0; i < n; i++) {
            const auto j = (size_t)((write - n + i + kSize) & kMask);
            const float vx = an.vecX[j], vy = an.vecY[j];
            if (std::isnan(vx) || std::isnan(vy)) {
                joined = false;
                continue;
            }
            const juce::Point<double> at(scope.centre + vx * scope.radius, scope.centre - vy * scope.radius);
            if (joined)
                pen.line(last.x, last.y, at.x, at.y);
            last = at;
            joined = true;
            sum += {vx, vy};
            count++;
        }
        // where the sound sits now: the mean of this frame's vectors
        if (count > 0)
            vector.mean = juce::Point<double>(sum.x / count, sum.y / count);
    }
    drawTrace(c, vector.trace, cx, cy);

    // ---- on top: the speaker levels as a shape, the mean as a dot, the speakers
    const float r = (float)scope.radius / scale;
    if (!paused())
        followSpeakerLevels(speakers);
    drawSpeakerShape(c, speakers, cx, cy, r);
    if (vector.mean.has_value()) {
        c.colour(th.text);
        c.disc(cx + (float)vector.mean->x * r, cy - (float)vector.mean->y * r, 3.5f * usc);
    }
    drawSpeakers(c, speakers, cx, cy, r);

    const double lfe = vector.levelDb[bn::kLfe];
    c.colour(th.dim);
    c.textR(fonts.note, "LFE " + (lfe > -100 ? bn::oneDecimal(lfe) + " dB" : String("--")), x + w - 14 * usc,
            y + h - 14 * usc);
    addHit(hVector, cx - size / 2, y, size, h);

    drawRoomGauges(c, cy - 34 * usc);
}

// Every speaker follows its energy: up at once, down at 24 dB per second, so the shape moves with the mix. The scale
// follows the loudest speaker (falls back 3 dB per second), so the shape always fills the circle, quiet mixes as well
// as loud ones.
void BinocularEditor::followSpeakerLevels(const bn::SpeakerSet& speakers) {
    for (size_t k = 0; k < vector.levelDb.size(); k++)
        vector.levelDb[k] = juce::jmax(10 * std::log10(an.channelPower[k] + 1e-20), vector.levelDb[k] - 24 * frameDt);
    double loudest = -120;
    for (int k = 0; k < speakers.onCircle; k++)
        loudest = juce::jmax(loudest, vector.levelDb[(size_t)speakers.circle[k]]);
    vector.topDb = juce::jmax(loudest, vector.topDb - 3 * frameDt);
}

// the speaker levels as one shape around the center: the loudest at the edge, 36 dB under it in the middle
void BinocularEditor::drawSpeakerShape(Canvas& c, const bn::SpeakerSet& speakers, float cx, float cy, float r) {
    juce::Path shape;
    for (int k = 0; k < speakers.onCircle; k++) {
        const int channel = speakers.circle[k];
        const float angle = (float)speakers.angles[channel];
        const double level = (vector.levelDb[(size_t)channel] - vector.topDb + 36) / 36;
        const float length = r * (float)juce::jlimit(0.0, 1.0, level);
        const juce::Point<float> at(cx + std::sin(angle) * length, cy - std::cos(angle) * length);
        if (k == 0)
            shape.startNewSubPath(at);
        else
            shape.lineTo(at);
    }
    shape.closeSubPath();
    c.colour(th.blue, 0.16f);
    c.g.fillPath(shape);
    c.colour(th.blue, 0.9f);
    c.g.strokePath(shape, juce::PathStrokeType(1.4f * usc, juce::PathStrokeType::curved));
}

// the speakers on the circle with their names; a speaker with sound is lit
void BinocularEditor::drawSpeakers(Canvas& c, const bn::SpeakerSet& speakers, float cx, float cy, float r) {
    for (int k = 0; k < speakers.onCircle; k++) {
        const int channel = speakers.circle[k];
        const float angle = (float)speakers.angles[channel];
        const float x = cx + std::sin(angle) * r, y = cy - std::cos(angle) * r;
        c.colour(th.panel);
        c.disc(x, y, 4 * usc);
        c.colour(vector.levelDb[(size_t)channel] > -60 ? th.blue : th.dim);
        c.ring(x, y, 4 * usc, 1.4f * usc);
        c.colour(th.muted);
        c.textC(fonts.label, speakers.names[channel], cx + std::sin(angle) * (r + 16 * usc),
                cy - std::cos(angle) * (r + 14 * usc));
    }
}

// left against right and front against rear
// (7.1: the rears count to their side and to the rear; in 5.1 channels 6 and 7 stay 0)
void BinocularEditor::drawRoomGauges(Canvas& c, float y) {
    const auto& p = an.channelPower;
    const auto compare = [](Gauge g, double a, double b, const char* first, const char* second, const char* even,
                            const char* shortFirst, const char* shortSecond) {
        if (a + b <= 1e-10)
            return g;
        const double d = 10 * std::log10((a + 1e-20) / (b + 1e-20));
        g.value = std::fabs(d) < 0.25 ? String(even)
                  : std::fabs(d) > 60
                      ? String(d > 0 ? first : second) + " only"
                      : String(d > 0 ? shortFirst : shortSecond) + " " + bn::oneDecimal(std::fabs(d)) + " dB";
        g.position = d / 12;
        return g;
    };
    drawBalanceGauge(c, gaugeX(0), y,
                     compare({hBalance, "Left / right", "--", 0, "L", "R"}, p[0] + p[4] + p[6], p[1] + p[5] + p[7],
                             "Left", "Right", "Centered", "L", "R"));
    drawBalanceGauge(c, gaugeX(1), y,
                     compare({hFrontRear, "Front / rear", "--", 0, "front", "rear"}, p[0] + p[1] + p[2],
                             p[4] + p[5] + p[6] + p[7], "Front", "Rear", "Even", "Front", "Rear"));
}

// =====================================================================================================================
//  Gauges
// =====================================================================================================================

// where a gauge begins: 0 left of the scope, 1 right of it
float BinocularEditor::gaugeX(int side) const {
    return side == 0 ? ux(16) + 26 * usc : ux(16) + fullWidth() - 26 * usc - kGaugeWidth * usc;
}

// what both kinds share: label, value, the empty bar, the words at its ends. The caller fills the bar in between.
template <class FillBar>
void BinocularEditor::drawGauge(Canvas& c, float x, float y, const Gauge& g, FillBar fillBar) {
    const float w = kGaugeWidth * usc, barY = y + 38 * usc, barH = 8 * usc;
    c.colour(th.muted);
    c.textC(fonts.label, g.label, x + w / 2, y);
    c.colour(th.text);
    c.textC(fonts.value, g.value, x + w / 2, y + 20 * usc);
    meterTrack(c, x, barY, w, barH, 4 * usc);
    c.colour(th.accent);
    const float mark = fillBar(w, barY, barH);
    c.colour(th.dim);
    c.vline(mark, barY - 2 * usc, barH + 4 * usc);
    c.textL(fonts.note, g.left, x, barY + barH + 9 * usc);
    c.textR(fonts.note, g.right, x + w, barY + barH + 9 * usc);
    addHit(g.id, x, y - 10 * usc, w, 76 * usc);
}

// a bar that grows from the middle to the louder side (position -1 .. 1, positive to the left)
void BinocularEditor::drawBalanceGauge(Canvas& c, float x, float y, const Gauge& g) {
    drawGauge(c, x, y, g, [&](float w, float barY, float barH) {
        const float f = (float)juce::jlimit(-1.0, 1.0, g.position);
        if (f > 0)
            c.box(x + w / 2 * (1 - f), barY, w / 2 * f, barH, 4 * usc);
        else if (f < 0)
            c.box(x + w / 2, barY, -w / 2 * f, barH, 4 * usc);
        return x + w / 2;
    });
}

// a bar that grows from the left (position 0 .. 1), with a mark at mark / range of its length
void BinocularEditor::drawLevelGauge(Canvas& c, float x, float y, const Gauge& g, float mark, float range) {
    drawGauge(c, x, y, g, [&](float w, float barY, float barH) {
        c.box(x, barY, w * (float)juce::jlimit(0.0, 1.0, g.position), barH, 4 * usc);
        return x + w * mark / range;
    });
}
