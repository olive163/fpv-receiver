// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal GoogleTest-compatible harness. Used when GoogleTest is unavailable
// (Linux verification builds, offline builds). Keeps the test sources identical
// on both platforms and adds zero bytes to the shipped Windows executable.
#pragma once

#include <cmath>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace minitest {

struct TestCase {
    const char* suite;
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& Registry() {
    static std::vector<TestCase> r;
    return r;
}

inline bool& CurrentOk() {
    static bool ok = true;
    return ok;
}

struct Registrar {
    Registrar(const char* suite, const char* name, void (*fn)()) {
        Registry().push_back({suite, name, fn});
    }
};

template <typename T>
    requires (!std::is_enum_v<T>)
inline std::string Describe(const T& value) {
    std::ostringstream o;
    o << value;
    return o.str();
}

template <typename T>
    requires std::is_enum_v<T>
inline std::string Describe(const T& value) {
    return std::to_string(static_cast<long long>(value));
}

inline void Report(bool condition, const char* file, int line, const char* expr,
                   const std::string& detail) {
    if (condition) return;
    CurrentOk() = false;
    std::cerr << "  " << file << ":" << line << ": " << expr;
    if (!detail.empty()) std::cerr << "  [" << detail << "]";
    std::cerr << '\n';
}

}  // namespace minitest

#define TEST(suite, name)                                                            \
    static void suite##_##name##_Body();                                             \
    static ::minitest::Registrar suite##_##name##_Reg(#suite, #name,                \
                                                      &suite##_##name##_Body);     \
    static void suite##_##name##_Body()

#define FPV_FAIL(expr, detail) \
    ::minitest::Report(false, __FILE__, __LINE__, expr, detail)

#define EXPECT_TRUE(x)                                                               \
    do {                                                                             \
        const bool fpv_c = static_cast<bool>((x));                                   \
        ::minitest::Report(fpv_c, __FILE__, __LINE__, #x, "");                      \
    } while (0)

#define EXPECT_FALSE(x) EXPECT_TRUE(!(x))

#define ASSERT_TRUE(x)                                                               \
    do {                                                                             \
        if (!static_cast<bool>((x))) {                                               \
            FPV_FAIL(#x, "");                                                        \
            return;                                                                  \
        }                                                                            \
    } while (0)

#define ASSERT_FALSE(x) ASSERT_TRUE(!(x))

#define EXPECT_EQ(a, b)                                                              \
    do {                                                                             \
        const auto fpv_a = (a);                                                      \
        const auto fpv_b = (b);                                                      \
        const bool fpv_c = (fpv_a == fpv_b);                                        \
        ::minitest::Report(fpv_c, __FILE__, __LINE__, #a " == " #b,                 \
                           fpv_c ? std::string()                                    \
                                 : ::minitest::Describe(fpv_a) + " vs " +          \
                                       ::minitest::Describe(fpv_b));                \
    } while (0)

#define ASSERT_EQ(a, b)                                                              \
    do {                                                                             \
        const auto fpv_a = (a);                                                      \
        const auto fpv_b = (b);                                                      \
        if (!(fpv_a == fpv_b)) {                                                     \
            FPV_FAIL(#a " == " #b, ::minitest::Describe(fpv_a) + " vs " +           \
                                       ::minitest::Describe(fpv_b));                \
            return;                                                                  \
        }                                                                            \
    } while (0)

#define EXPECT_NE(a, b)                                                              \
    do {                                                                             \
        const auto fpv_a = (a);                                                      \
        const auto fpv_b = (b);                                                      \
        ::minitest::Report(!(fpv_a == fpv_b), __FILE__, __LINE__, #a " != " #b, ""); \
    } while (0)

#define EXPECT_GT(a, b) EXPECT_TRUE((a) > (b))
#define EXPECT_LT(a, b) EXPECT_TRUE((a) < (b))
#define EXPECT_GE(a, b) EXPECT_TRUE((a) >= (b))
#define EXPECT_LE(a, b) EXPECT_TRUE((a) <= (b))

#define EXPECT_NEAR(a, b, eps)                                                       \
    do {                                                                             \
        const double fpv_d = static_cast<double>(a) - static_cast<double>(b);       \
        ::minitest::Report(std::abs(fpv_d) <= static_cast<double>(eps), __FILE__,   \
                           __LINE__, #a " ~= " #b,                                 \
                           ::minitest::Describe(fpv_d));                            \
    } while (0)

#define EXPECT_STREQ(a, b)                                                           \
    do {                                                                             \
        const char* fpv_a = (a);                                                     \
        const char* fpv_b = (b);                                                     \
        ::minitest::Report(fpv_a && fpv_b && std::strcmp(fpv_a, fpv_b) == 0,       \
                           __FILE__, __LINE__, #a " == " #b, "");                   \
    } while (0)
