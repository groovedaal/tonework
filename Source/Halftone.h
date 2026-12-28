// The printed dots of the Halftone direction, for native interfaces. No dependencies; the picture is premultiplied ARGB, like juce::Image::ARGB.
// Same screen as tools/halftone.js: round dots at 45 degrees, 4.6px apart, that melt together as they grow.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace groovedaal
{
inline float smooth (float v) { const float x = std::clamp (v, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// Tone of a knob at (dx, dy) from its centre: a ball, bright on the side where the hand points. radius is 0.325 of the dial, angle in radians from the top.
// held prints it solid. The hand itself is a gap in the ink: draw it afterwards in the chassis colour.
inline float knobTone (float dx, float dy, float radius, float angle, bool held = false)
{
    const float r = std::hypot (dx, dy), rim = smooth ((radius - r) / 2.5f + 0.35f);
    if (r > radius) return 0.0f;
    if (held) return 0.97f * rim;
    const float ux = std::sin (angle), uy = -std::cos (angle), along = dx * ux + dy * uy;
    const float cut = along > 0.0f ? smooth (1.8f - std::abs (dx * uy - dy * ux) / 5.0f) * 0.97f : 0.0f;
    const float side = std::pow ((1.0f + (r > 0.0f ? along / r : 0.0f)) / 2.0f, 1.7f);
    return rim * std::max (cut, std::min (0.97f, (0.05f + 0.8f * side) * (0.35f + 0.65f * smooth (r / radius * 1.3f))));
}

// Prints tone(x, y), 0 to 1, in one colour (0xffrrggbb). x and y are interface pixels: pass the picture's place in the window as originX and originY,
// so that every picture shares one screen of dots. scale is device pixels per interface pixel; stride counts pixels, not bytes.
// Every dot asks for its tone once, whatever its size on screen.
template <typename Tone>
void printTone (std::uint32_t* pixels, int width, int height, int stride, float scale, float originX, float originY, std::uint32_t colour, Tone&& tone)
{
    constexpr float pitch = 4.6f, h = 0.70710678f; const float w = (float) width / scale, t = (float) height / scale;
    const int u0 = (int) std::floor ((originX + originY) * h / pitch) - 1, u1 = (int) std::floor ((originX + w + originY + t) * h / pitch) + 1;
    const int v0 = (int) std::floor ((originY - originX - w) * h / pitch) - 1, v1 = (int) std::floor ((originY + t - originX) * h / pitch) + 1, across = u1 - u0 + 1;
    std::vector<float> reach ((std::size_t) (across * (v1 - v0 + 1)), -1.0f);      // radius of each dot, in pitches
    for (int v = v0; v <= v1; ++v)
        for (int u = u0; u <= u1; ++u)
        {
            const float cx = (float) u + 0.5f, cy = (float) v + 0.5f, x = (cx - cy) * h * pitch, y = (cx + cy) * h * pitch;
            if (x < originX - pitch || y < originY - pitch || x > originX + w + pitch || y > originY + t + pitch) continue;
            if (const float ink = tone (x, y); ink > 0.012f) reach[(std::size_t) ((v - v0) * across + u - u0)] = 0.76f * std::pow (ink, 0.56f);
        }
    for (int py = 0; py < height; ++py)
        for (int px = 0; px < width; ++px)
        {
            const float x = originX + ((float) px + 0.5f) / scale, y = originY + ((float) py + 0.5f) / scale, qx = (x + y) * h / pitch, qy = (y - x) * h / pitch;
            const int bx = (int) std::floor (qx), by = (int) std::floor (qy); float sum = 0.0f;
            for (int v = std::max (v0, by - 1); v <= std::min (v1, by + 1); ++v)
                for (int u = std::max (u0, bx - 1); u <= std::min (u1, bx + 1); ++u)
                {
                    const float r = reach[(std::size_t) ((v - v0) * across + u - u0)]; if (r < 0.0f) continue;
                    const float dx = qx - (float) u - 0.5f, dy = qy - (float) v - 0.5f, d = std::sqrt (dx * dx + dy * dy) - r;
                    if (d < 0.6f) sum += std::exp (-14.0f * d);
                }
            const float a = sum > 0.0f ? smooth (0.5f + std::log (sum) / 14.0f * pitch * scale) : 0.0f;
            const auto part = [&] (int shift) { return (std::uint32_t) std::lround ((float) ((colour >> shift) & 255u) * a) << shift; };
            pixels[py * stride + px] = a > 0.0f ? ((std::uint32_t) std::lround (255.0f * a) << 24) | part (16) | part (8) | part (0) : 0u;
        }
}
} // namespace groovedaal
