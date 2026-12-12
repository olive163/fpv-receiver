// SPDX-License-Identifier: GPL-3.0-or-later
// Only compiled when GoogleTest is not available (see CMakeLists.txt).
#ifndef FPV_HAVE_GTEST
#include "minitest.hpp"

int main() {
    int failed = 0;
    const auto& tests = minitest::Registry();
    std::cout << "[==========] Running " << tests.size() << " tests\n";
    for (const auto& t : tests) {
        minitest::CurrentOk() = true;
        t.fn();
        if (minitest::CurrentOk()) {
            std::cout << "[       OK ] " << t.suite << "." << t.name << '\n';
        } else {
            std::cerr << "[  FAILED  ] " << t.suite << "." << t.name << '\n';
            ++failed;
        }
    }
    std::cout << "[==========] " << tests.size() - static_cast<std::size_t>(failed)
              << " / " << tests.size() << " passed\n";
    return failed == 0 ? 0 : 1;
}
#endif
