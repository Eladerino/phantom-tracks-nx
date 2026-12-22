// Android controllers whose L2 / R2 are plain buttons, not axes (many small pads). SDL knows the triggers of the ones in
// its list (the Switch Pro Controller); for any other it makes a mapping up, from the axes alone: no triggers at all.
#pragma once

#include <string>

namespace ntr {

// An SDL mapping with the triggers it lacks added: SDL's Android joystick has L2 as button 15 and R2 as 16. A mapping
// that gives either button another job stays as it is.
inline std::string with_button_triggers(std::string mapping) {
    const auto has = [&](const char* s) { return mapping.find(s) != std::string::npos; };
    if (mapping.empty() || has(":b15,") || has(":b16,")) return mapping;
    if (mapping.back() != ',') mapping += ',';
    const bool left = has(",lefttrigger:"), right = has(",righttrigger:");
    if (!left) mapping += "lefttrigger:b15,";
    if (!right) mapping += "righttrigger:b16,";
    return mapping;
}

}  // namespace ntr
