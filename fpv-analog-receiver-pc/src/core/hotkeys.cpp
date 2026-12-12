// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/hotkeys.hpp"

#include <algorithm>
#include <cctype>

namespace fpv {

namespace {

std::vector<std::string> Split(std::string_view combo) {
    std::vector<std::string> parts;
    std::string current;
    for (char c : combo) {
        if (c == '+') {
            if (!current.empty()) parts.push_back(std::move(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) parts.push_back(std::move(current));
    return parts;
}

std::string Upper(std::string_view s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return r;
}

bool ParseKey(std::string_view token, int& key) noexcept {
    const std::string t = Upper(token);
    if (t == "F1") key = 0x70;
    else if (t == "F5") key = vk::F5;
    else if (t == "F9") key = vk::F9;
    else if (t == "F11") key = vk::F11;
    else if (t == "F12") key = vk::F12;
    else if (t == "TAB") key = vk::Tab;
    else if (t == "ESC" || t == "ESCAPE") key = vk::Escape;
    else if (t == "SPACE") key = vk::Space;
    else if (t.size() == 1 && std::isalnum(static_cast<unsigned char>(t[0]))) {
        key = static_cast<int>(std::toupper(static_cast<unsigned char>(t[0])));
    } else {
        return false;
    }
    return true;
}

}  // namespace

bool HotkeyMap::ParseCombo(std::string_view combo, KeyEvent& out) noexcept {
    out = {};
    const auto parts = Split(combo);
    if (parts.empty()) return false;
    bool haveKey = false;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const std::string t = Upper(parts[i]);
        if (i + 1 < parts.size()) {
            if (t == "CTRL" || t == "CONTROL") { out.ctrl = true; continue; }
            if (t == "ALT") { out.alt = true; continue; }
            if (t == "SHIFT") { out.shift = true; continue; }
        }
        if (haveKey) return false;
        if (!ParseKey(t, out.key)) return false;
        haveKey = true;
    }
    return haveKey;
}

HotkeyMap::HotkeyMap() {
    const HotkeyBinding defaults[] = {
        {"F11", Action::ToggleFullscreen},
        {"CTRL+R", Action::ToggleRecord},
        {"F12", Action::Screenshot},
        {"CTRL+S", Action::Screenshot},
        {"TAB", Action::NextSource},
        {"SHIFT+TAB", Action::PrevSource},
        {"CTRL+O", Action::ToggleOsd},
        {"CTRL+T", Action::ToggleAlwaysOnTop},
        {"F5", Action::RefreshDevices},
        {"ESC", Action::Quit},
    };
    for (const auto& b : defaults) {
        KeyEvent e;
        if (!ParseCombo(b.combo, e)) continue;
        bindings_.push_back(b);
        keys_.push_back(e);
        actions_.push_back(b.action);
    }
}

Action HotkeyMap::Match(const KeyEvent& e) const noexcept {
    for (std::size_t i = 0; i < keys_.size(); ++i) {
        const KeyEvent& k = keys_[i];
        if (k.key == e.key && k.ctrl == e.ctrl && k.alt == e.alt && k.shift == e.shift) {
            return actions_[i];
        }
    }
    return Action::None;
}

}  // namespace fpv
