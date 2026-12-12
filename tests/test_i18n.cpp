// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/i18n.hpp"

using namespace fpv;

TEST(I18n, EveryStringExistsInBothLanguages) {
    EXPECT_EQ(StrCount(), static_cast<std::size_t>(51));
    for (std::size_t i = 0; i < StrCount(); ++i) {
        const Str id = static_cast<Str>(i);
        const char* ru = Tr(id, Language::Russian);
        const char* en = Tr(id, Language::English);
        ASSERT_TRUE(ru != nullptr);
        ASSERT_TRUE(en != nullptr);
        EXPECT_TRUE(ru[0] != '\0');
        EXPECT_TRUE(en[0] != '\0');
    }
}

TEST(I18n, LanguageCodes) {
    EXPECT_STREQ(LanguageCode(Language::Russian), "ru");
    EXPECT_STREQ(LanguageCode(Language::English), "en");
    EXPECT_TRUE(LanguageFromCode("en") == Language::English);
    EXPECT_TRUE(LanguageFromCode("de") == Language::Russian);  // unknown -> fallback
}

TEST(I18n, OutOfRangeIsSafe) {
    EXPECT_STREQ(Tr(static_cast<Str>(9999), Language::Russian), "");
}
