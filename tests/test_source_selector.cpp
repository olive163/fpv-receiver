// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_common.hpp"

#include "fpv/core/source_selector.hpp"

using namespace fpv;

namespace {
SourceDescriptor Make(const char* id, SourceKind kind, const char* link = "") {
    SourceDescriptor d;
    d.id = id;
    d.displayName = id;
    d.kind = kind;
    d.symbolicLink = link;
    return d;
}
}  // namespace

TEST(SourceSelector, DedupeKeepsFirstOccurrence) {
    std::vector<SourceDescriptor> in = {
        Make("mf:a", SourceKind::MediaFoundation),
        Make("dshow:a", SourceKind::DirectShow),
        Make("mf:a", SourceKind::MediaFoundation),  // exact duplicate id
        Make("", SourceKind::Mock),                 // invalid entry dropped
    };
    const auto out = SourceSelector::Dedupe(in);
    ASSERT_EQ(out.size(), static_cast<std::size_t>(2));
    EXPECT_EQ(out[0].id, std::string("mf:a"));
    EXPECT_EQ(out[1].id, std::string("dshow:a"));
}

TEST(SourceSelector, UsbKeyExtraction) {
    EXPECT_EQ(SourceSelector::UsbKey("\\\\?\\usb#vid_1b80&pid_e1c4#5&2f3a0b8c&0&1"),
              std::string("vid_1b80&pid_e1c4"));
    EXPECT_EQ(SourceSelector::UsbKey("\\\\?\\USB#VID_0BDA&PID_2838#00000001"),
              std::string("vid_0bda&pid_2838"));
    EXPECT_EQ(SourceSelector::UsbKey("mock:0"), std::string(""));
    EXPECT_EQ(SourceSelector::UsbKey("\\\\?\\usb#vid_1b80"), std::string(""));
}

TEST(SourceSelector, GroupByPhysicalDevice) {
    const std::vector<SourceDescriptor> sources = {
        Make("mf:a", SourceKind::MediaFoundation, "\\\\?\\usb#vid_1b80&pid_e1c4#aaa"),
        Make("dshow:a", SourceKind::DirectShow, "\\\\?\\usb#vid_1b80&pid_e1c4#aaa"),
        Make("mf:b", SourceKind::MediaFoundation, "\\\\?\\usb#vid_0bda&pid_2838#bbb"),
        Make("mock:0", SourceKind::Mock, "mock:0"),
    };
    const auto groups = SourceSelector::GroupByPhysicalDevice(sources);
    ASSERT_EQ(groups.size(), static_cast<std::size_t>(3));
    EXPECT_EQ(groups[0].size(), static_cast<std::size_t>(2));
    EXPECT_EQ(groups[1].size(), static_cast<std::size_t>(1));
    EXPECT_EQ(groups[2].size(), static_cast<std::size_t>(1));
}

TEST(SourceSelector, SelectionAndCycling) {
    SourceSelector sel;
    sel.SetSources({Make("a", SourceKind::MediaFoundation),
                    Make("b", SourceKind::DirectShow),
                    Make("c", SourceKind::RtlSdr)});
    EXPECT_EQ(sel.Count(), static_cast<std::size_t>(3));

    EXPECT_TRUE(sel.Select("b"));
    EXPECT_EQ(sel.SelectedId(), std::string("b"));
    EXPECT_FALSE(sel.Select("nope"));

    EXPECT_EQ(sel.Cycle(1), std::string("c"));
    EXPECT_EQ(sel.Cycle(1), std::string("a"));   // wraps forward
    EXPECT_EQ(sel.Cycle(-1), std::string("c"));  // wraps backward
    EXPECT_TRUE(sel.Selected() != nullptr);
}

TEST(SourceSelector, PreferredSourcePolicy) {
    SourceSelector sel;
    sel.SetSources({Make("dshow:cam", SourceKind::DirectShow),
                    Make("mf:cam", SourceKind::MediaFoundation),
                    Make("sdr:0", SourceKind::RtlSdr)});

    // Remembered id always wins.
    EXPECT_EQ(sel.Preferred("sdr:0", CaptureBackend::Auto), std::string("sdr:0"));
    // Explicit backend preference.
    EXPECT_EQ(sel.Preferred("", CaptureBackend::DirectShow), std::string("dshow:cam"));
    // Auto prefers Media Foundation (UVC class driver, lower latency).
    EXPECT_EQ(sel.Preferred("", CaptureBackend::Auto), std::string("mf:cam"));

    SourceSelector sdrOnly;
    sdrOnly.SetSources({Make("sdr:0", SourceKind::RtlSdr), Make("dshow:x", SourceKind::DirectShow)});
    EXPECT_EQ(sdrOnly.Preferred("", CaptureBackend::MediaFoundation), std::string("dshow:x"));

    SourceSelector empty;
    EXPECT_EQ(empty.Preferred("", CaptureBackend::Auto), std::string(""));

    sel.SelectPreferred("mf:cam", CaptureBackend::Auto);
    EXPECT_EQ(sel.SelectedId(), std::string("mf:cam"));
}

TEST(SourceSelector, SetSourcesDropsStaleSelection) {
    SourceSelector sel;
    sel.SetSources({Make("a", SourceKind::MediaFoundation), Make("b", SourceKind::MediaFoundation)});
    ASSERT_TRUE(sel.Select("b"));
    sel.SetSources({Make("c", SourceKind::MediaFoundation)});
    EXPECT_EQ(sel.SelectedId(), std::string(""));
    EXPECT_EQ(sel.Cycle(1), std::string("c"));
}
