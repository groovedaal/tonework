// Built from tokens.json by tools/build.js. Do not edit by hand.
#pragma once
#include <cstdint>

namespace groovedaal
{
struct Palette { std::uint32_t chassis, surface, surface2, surface3, key, keyDark, ink, inkMuted, onKey, line, rule, tick, screen, screenRaised, screenLine, screenOff, screenInk, screenMuted, tonework, warpsynth, lunar, onSignal, toneworkLit, warpsynthLit, lunarLit, onLit; };
inline constexpr Palette panel { 0xffd5dce1, 0xffe6ebee, 0xffdde4e8, 0xffe6ebee, 0xfffafcfd, 0xff1a2127, 0xff11161b, 0xff45525c, 0xff11161b, 0xff6b7983, 0xffaab5bd, 0xffa3afb8, 0xff11171c, 0xff1e272e, 0xff72838f, 0xff2c3740, 0xfff4f9fb, 0xffa9bac4, 0xff1b3cff, 0xff006f66, 0xff00689a, 0xffffffff, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b };
inline constexpr Palette replica { 0xff212427, 0xff212427, 0xff212427, 0xff212427, 0xffe2e6e6, 0xff15181b, 0xffeef3f5, 0xffb3bfc6, 0xff11161b, 0xff76838b, 0xffc9d2d6, 0xff8a969d, 0xff0b1013, 0xff161e23, 0xff72838f, 0xff1d272d, 0xfff4f9fb, 0xffa9bac4, 0xff5577ff, 0xff00907f, 0xff0088bd, 0xff07090b, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b };
inline constexpr Palette outline { 0xff050607, 0xff050607, 0xff050607, 0xff050607, 0xff050607, 0xfff4f9fb, 0xfff4f9fb, 0xffa9bac4, 0xfff4f9fb, 0xffdfe8ec, 0xff5c6870, 0xff7b888f, 0xff03080a, 0xff0a1317, 0xff6f8490, 0xff15242a, 0xfff4f9fb, 0xffa3b3bd, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b };
inline constexpr Palette powder { 0xff1a1c1f, 0xff1a1c1f, 0xff1a1c1f, 0xff1a1c1f, 0xff2b2f33, 0xff101214, 0xfff3f6f7, 0xffb3bfc6, 0xfff3f6f7, 0xff87939a, 0xffdfe6e9, 0xff69757c, 0xff0b0d0f, 0xff1c2024, 0xff72838f, 0xff252b30, 0xfff4f9fb, 0xffa9bac4, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b };
inline constexpr Palette soyuz { 0xff0b0d15, 0xff0b0d15, 0xff0b0d15, 0xff0b0d15, 0xff0b0d15, 0xff8ea3ff, 0xff8ea3ff, 0xff8ea3ff, 0xff8ea3ff, 0xff8ea3ff, 0xff6577c0, 0xff46527f, 0xff8ea3ff, 0xff8ea3ff, 0xff0b0d15, 0xff7489e0, 0xff0b0d15, 0xff0b0d15, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff0b0d15, 0xff0b0d15, 0xff0b0d15, 0xff0b0d15, 0xff8ea3ff };
inline constexpr Palette matrix { 0xff07090b, 0xff12171b, 0xff171d22, 0xff12171b, 0xff232b32, 0xff050708, 0xffeef5f8, 0xffa3b3bd, 0xffeef5f8, 0xff667681, 0xff29323a, 0xff3d4952, 0xff000000, 0xff12171b, 0xff667681, 0xff20282e, 0xfff4f9fb, 0xffa3b3bd, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b, 0xff8ea3ff, 0xff4fe0c4, 0xff4fd2f5, 0xff07090b };
inline constexpr Palette laminate { 0xffcfe4ef, 0xfff3f8fa, 0xffa8d5ee, 0xffdfe3ff, 0xffffffff, 0xff0d1217, 0xff0d1217, 0xff2f3f4b, 0xff0d1217, 0xff0d1217, 0xff0d1217, 0xff7d96a5, 0xff101b5e, 0xff1a2878, 0xff8391dd, 0xff2b3a90, 0xfff4f9fb, 0xffb7c6f2, 0xff1b3cff, 0xff006f66, 0xff005f94, 0xffffffff, 0xff9fb1ff, 0xff5fe8ce, 0xff6ad9f7, 0xff0d1217 };

inline constexpr float space1 = 4.0f;
inline constexpr float space2 = 8.0f;
inline constexpr float space3 = 12.0f;
inline constexpr float space4 = 16.0f;
inline constexpr float space5 = 24.0f;
inline constexpr float space6 = 32.0f;
inline constexpr float cap = 44.0f;
inline constexpr float header = 64.0f;

struct TextStyle { const char* file; float size; float lineHeight; float trackingEm; };
inline constexpr TextStyle nameText { "FifteenTwenty-Demi.otf", 36.0f, 1.00f, -0.15f };
inline constexpr TextStyle titleText { "FifteenTwenty-Bold.otf", 18.0f, 1.20f, 0.00f };
inline constexpr TextStyle labelText { "FifteenTwenty-Bold.otf", 14.0f, 1.30f, 0.00f };
inline constexpr TextStyle presetText { "FifteenTwenty.otf", 15.0f, 1.20f, 0.00f };
inline constexpr TextStyle valueText { "FifteenTwenty.otf", 12.0f, 1.30f, 0.00f };
inline constexpr TextStyle bodyText { "FifteenTwenty.otf", 15.0f, 1.55f, 0.00f };
} // namespace groovedaal
