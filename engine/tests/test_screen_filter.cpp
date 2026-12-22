#undef NDEBUG  // (a Release test must still run the assertions)
#include <cassert>
#include <string>

#include "screen_filter.hpp"

int main() {
    static_assert(ntr::kScreenFilterCount == 11, "None + 10 GLSL screen filters");
    assert(ntr::screen_filter_fragment_source(ntr::ScreenFilter::None) == nullptr);
    assert(ntr::screen_filter_glsl(ntr::ScreenFilter::None, false).empty());
    assert(!ntr::screen_filter_has_strength(ntr::ScreenFilter::None));
    assert(!ntr::screen_filter_has_strength(ntr::ScreenFilter::Sharp));
    assert(ntr::screen_filter_has_strength(ntr::ScreenFilter::Crt));

    for (int i = 1; i < ntr::kScreenFilterCount; ++i) {
        const auto f = ntr::ScreenFilter(i);
        const std::string desktop = ntr::screen_filter_glsl(f, false);
        const std::string gles = ntr::screen_filter_glsl(f, true);
        assert(!desktop.empty() && !gles.empty());
        assert(desktop.find("#version 330 core") == 0);
        assert(gles.find("#version 300 es") == 0);
        assert(gles.find("precision highp float;") != std::string::npos);
        assert(gles.find("precision highp sampler2DArray;") != std::string::npos);
        // Adreno 5xx driver rule: no integer shift operators in shaders.
        assert(desktop.find("<<") == std::string::npos && desktop.find(">>") == std::string::npos);
        assert(std::string(ntr::screen_filter_name(f)) != "?");
        assert(!std::string(ntr::screen_filter_help(f)).empty());
        assert(ntr::parse_screen_filter(ntr::screen_filter_key(f)) == f);
        assert(ntr::parse_screen_filter(std::to_string(i)) == f);
    }

    assert(ntr::parse_screen_filter("") == ntr::ScreenFilter::None);
    assert(ntr::parse_screen_filter("LCD Grid + Handheld Color") == ntr::ScreenFilter::LcdGridHandheldColor);
    assert(ntr::parse_screen_filter("crt-plus") == ntr::ScreenFilter::CrtPlus);
    return 0;
}
