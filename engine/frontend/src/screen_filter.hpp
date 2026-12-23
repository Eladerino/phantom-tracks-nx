#pragma once

#include <array>
#include <cctype>
#include <string>
#include <string_view>

namespace ntr {

enum class ScreenFilter {
    None = 0,
    Sharp,
    Smooth,
    Crt,
    Scanlines,
    LcdGrid,
    HandheldColor,
    LcdGridHandheldColor,
    CrtPlus,
    EdgeSmoothing,
    DsColour,
    Count
};

constexpr int kScreenFilterCount = int(ScreenFilter::Count);

const char* screen_filter_name(ScreenFilter f);
const char* screen_filter_key(ScreenFilter f);
const char* screen_filter_help(ScreenFilter f);
ScreenFilter parse_screen_filter(std::string_view s);
bool screen_filter_has_strength(ScreenFilter f);
bool screen_filter_uses_nearest(ScreenFilter f);

// Fragment shader bodies (without #version / precision header), indexed by int(ScreenFilter). 0 (None) is nullptr.
const char* screen_filter_fragment_source(ScreenFilter f);

// Complete GLSL source for desktop GL 3.3 core (`es = false`) or GLSL ES 3.00 es (`es = true`), or empty for None.
std::string screen_filter_glsl(ScreenFilter f, bool es);

}  // namespace ntr
