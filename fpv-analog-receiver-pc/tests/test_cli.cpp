// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/cli.hpp"

using namespace fpv;

TEST(Cli, DefaultsWhenNoArgs) {
    const char* argv[] = {"fpv-analog-receiver"};
    const CliOptions o = ParseCommandLine(1, argv);
    EXPECT_FALSE(o.help);
    EXPECT_FALSE(o.demo);
    EXPECT_FALSE(o.headless);
    EXPECT_EQ(o.maxFrames, 0u);
    EXPECT_TRUE(o.logLevel.empty());
    EXPECT_TRUE(o.errors.empty());
}

TEST(Cli, EqualsSyntax) {
    const char* argv[] = {"fpv", "--demo", "--frames=120", "--log-level=debug",
                          "--device=mf:cam", "--dump-iq=/tmp/x.iq"};
    const CliOptions o = ParseCommandLine(6, argv);
    EXPECT_TRUE(o.demo);
    EXPECT_EQ(o.maxFrames, 120u);
    EXPECT_EQ(o.logLevel, std::string("debug"));
    EXPECT_EQ(o.deviceId, std::string("mf:cam"));
    EXPECT_EQ(o.iqDumpPath, std::string("/tmp/x.iq"));
    EXPECT_TRUE(o.errors.empty());
}

TEST(Cli, SpaceSeparatedValues) {
    const char* argv[] = {"fpv", "--log-level", "warn", "--frames", "5"};
    const CliOptions o = ParseCommandLine(5, argv);
    EXPECT_EQ(o.logLevel, std::string("warn"));
    EXPECT_EQ(o.maxFrames, 5u);
    EXPECT_TRUE(o.errors.empty());
}

TEST(Cli, UnknownOptionIsReportedNotFatal) {
    const char* argv[] = {"fpv", "--nonsense", "--demo"};
    const CliOptions o = ParseCommandLine(3, argv);
    EXPECT_EQ(o.errors.size(), static_cast<std::size_t>(1));
    EXPECT_TRUE(o.demo);  // still parsed the rest
}

TEST(Cli, MissingValueIsReported) {
    const char* argv[] = {"fpv", "--log-level"};
    const CliOptions o = ParseCommandLine(2, argv);
    EXPECT_EQ(o.errors.size(), static_cast<std::size_t>(1));
}

TEST(Cli, UsageMentionsCriticalOptions) {
    const std::string usage = UsageText();
    EXPECT_TRUE(usage.find("--list-devices") != std::string::npos);
    EXPECT_TRUE(usage.find("--headless") != std::string::npos);
    EXPECT_TRUE(usage.find("--dump-iq") != std::string::npos);
    EXPECT_TRUE(usage.find("F11") != std::string::npos);
}
