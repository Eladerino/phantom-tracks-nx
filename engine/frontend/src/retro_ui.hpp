// What RetroAchievements puts on the screen (retro_achievements.hpp): the toast when one is earned, and the Switch's
// keyboard for signing in.
#pragma once

#include <algorithm>
#include <string>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include "gl_present.hpp"
#include "retro_achievements.hpp"
#include "ui_text.hpp"

namespace ntr {

// At the top, in the middle; slides in and out.
inline void draw_retro_toast(GlPresenter& gl, const RetroToast& t, int win_w, float ui) {
    const float in = std::min(1.0f, t.shown / 0.06f), out = std::min(1.0f, (1.0f - t.shown) / 0.07f);
    const float k = 1.0f - std::clamp(std::min(in, out), 0.0f, 1.0f), slide = 1.0f - k * k * k;
    const std::string head = t.points ? "ACHIEVEMENT  +" + std::to_string(t.points) : "RETROACHIEVEMENTS";
    const float room = float(win_w) - 64 * ui;
    const auto fits = [&](float px, const std::string& s) {  // (the size `s` fits the window at)
        const float w = ui_text_width(px, s);
        return w > room ? px * room / w : px;
    };
    const float a = 11 * ui, b = fits(17 * ui, t.title), c = fits(12 * ui, t.description);
    const float w = 32 * ui + std::max({ui_text_width(a, head), ui_text_width(b, t.title), ui_text_width(c, t.description)});
    const float h = 72 * ui, x = (float(win_w) - w) / 2, y = -h + (h + 14 * ui) * slide;
    gl.round_rect({x, y, w, h}, 10 * ui, 0xF0161822u);
    gl.round_rect({x, y, w, h}, 10 * ui, 0xFFF5C542u, 2 * ui);
    gl.ui_text(x + w / 2, y + 16 * ui, a, head, 0xFFF5C542u, 1);
    gl.ui_text(x + w / 2, y + 36 * ui, b, t.title, 0xFFFFFFFFu, 1);
    gl.ui_text(x + w / 2, y + 56 * ui, c, t.description, 0xFFB8C0D0u, 1);
}

#ifdef __SWITCH__
// The system's keyboard. False: closed without a word; `failed` says it could not be opened at all.
inline bool switch_keyboard(const char* guide, bool password, std::string& text, bool& failed) {
    SwkbdConfig k;
    failed = R_FAILED(swkbdCreate(&k, 0));
    if (failed) return false;
    if (password) swkbdConfigMakePresetPassword(&k);
    else swkbdConfigMakePresetDefault(&k);
    swkbdConfigSetHeaderText(&k, guide);
    swkbdConfigSetGuideText(&k, guide);
    char out[256] = "";
    const Result rc = swkbdShow(&k, out, sizeof out);
    swkbdClose(&k);
    if (R_SUCCEEDED(rc)) text = out;
    std::fill(out, out + sizeof out, '\0');
    failed = R_FAILED(rc) && rc != MAKERESULT(Module_Libnx, LibnxError_LibAppletBadExit);  // (that one: the player closed it)
    return R_SUCCEEDED(rc) && !text.empty();
}
#endif

// The menu's RetroAchievements row was chosen: signs out, or asks for the name and password and signs in. What to tell
// the player ("": nothing). On the main thread.
inline std::string retro_row(RetroAchievements& retro) {
    if (retro.status().signed_in()) {
        retro.sign_out();
        return "Signed out of RetroAchievements";
    }
#ifdef __SWITCH__
    std::string user, password;
    bool failed = false;
    if (switch_keyboard("RetroAchievements user name", false, user, failed) &&
        switch_keyboard("RetroAchievements password", true, password, failed)) {
        retro.sign_in(user, password);
        std::fill(password.begin(), password.end(), '\0');
        return "Signing in to RetroAchievements...";
    }
    if (failed) return "The keyboard could not be opened";
#endif
    return {};
}

}  // namespace ntr
