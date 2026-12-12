// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/hotkeys.hpp"

using namespace fpv;

TEST(Hotkeys, ParseCombo) {
    KeyEvent e;
    ASSERT_TRUE(HotkeyMap::ParseCombo("CTRL+R", e));
    EXPECT_TRUE(e.ctrl);
    EXPECT_FALSE(e.alt);
    EXPECT_EQ(e.key, vk::R);

    ASSERT_TRUE(HotkeyMap::ParseCombo("f11", e));
    EXPECT_EQ(e.key, vk::F11);
    EXPECT_FALSE(e.ctrl);

    ASSERT_TRUE(HotkeyMap::ParseCombo("shift+tab", e));
    EXPECT_TRUE(e.shift);
    EXPECT_EQ(e.key, vk::Tab);

    ASSERT_TRUE(HotkeyMap::ParseCombo("ALT+CTRL+S", e));
    EXPECT_TRUE(e.alt);
    EXPECT_TRUE(e.ctrl);
    EXPECT_EQ(e.key, vk::S);

    EXPECT_FALSE(HotkeyMap::ParseCombo("", e));
    EXPECT_FALSE(HotkeyMap::ParseCombo("!!", e));
    EXPECT_FALSE(HotkeyMap::ParseCombo("CTRL+", e));
}

TEST(Hotkeys, DefaultBindingsMatch) {
    const HotkeyMap map;
    EXPECT_TRUE(map.Match({vk::F11, false, false, false}) == Action::ToggleFullscreen);
    EXPECT_TRUE(map.Match({vk::R, true, false, false}) == Action::ToggleRecord);
    EXPECT_TRUE(map.Match({vk::F12, false, false, false}) == Action::Screenshot);
    EXPECT_TRUE(map.Match({vk::S, true, false, false}) == Action::Screenshot);
    EXPECT_TRUE(map.Match({vk::Tab, false, false, false}) == Action::NextSource);
    EXPECT_TRUE(map.Match({vk::Tab, false, false, true}) == Action::PrevSource);
    EXPECT_TRUE(map.Match({vk::O, true, false, false}) == Action::ToggleOsd);
    EXPECT_TRUE(map.Match({vk::T, true, false, false}) == Action::ToggleAlwaysOnTop);
    EXPECT_TRUE(map.Match({vk::F5, false, false, false}) == Action::RefreshDevices);
    EXPECT_TRUE(map.Match({vk::Escape, false, false, false}) == Action::Quit);

    // Modifier state is part of the match, not ignored.
    EXPECT_TRUE(map.Match({vk::F11, true, false, false}) == Action::None);
    EXPECT_TRUE(map.Match({0x41, false, false, false}) == Action::None);
    EXPECT_FALSE(map.Bindings().empty());
}
