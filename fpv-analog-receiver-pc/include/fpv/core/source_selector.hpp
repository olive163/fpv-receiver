// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fpv {

/// Owns the device list and the "which source is active" decision.
/// Deliberately platform independent so it can be unit-tested on any OS.
class SourceSelector {
public:
    void SetSources(std::vector<SourceDescriptor> sources);
    [[nodiscard]] const std::vector<SourceDescriptor>& Sources() const noexcept {
        return sources_;
    }
    [[nodiscard]] std::size_t Count() const noexcept { return sources_.size(); }
    [[nodiscard]] const std::string& SelectedId() const noexcept { return selectedId_; }
    [[nodiscard]] const SourceDescriptor* Selected() const;
    [[nodiscard]] const SourceDescriptor* FindById(std::string_view id) const;

    bool Select(std::string_view id);
    /// Remembered device first, then backend preference, then first available.
    [[nodiscard]] std::string Preferred(const std::string& rememberedId,
                                       CaptureBackend preferred) const;
    void SelectPreferred(const std::string& rememberedId, CaptureBackend preferred);

    /// Move selection by `direction` entries, wrapping around. Returns new id.
    std::string Cycle(int direction = 1);

    /// Remove exact duplicate ids, preserving the original (MF-first) order.
    static std::vector<SourceDescriptor> Dedupe(std::vector<SourceDescriptor> sources);

    /// Extract "vid_1b80&pid_e1c4" style key from a Windows symbolic link.
    /// Returns an empty string when the link contains no VID/PID pair.
    static std::string UsbKey(std::string_view symbolicLink);

    /// Sources sharing a USB key are the same physical device on two APIs.
    static std::vector<std::vector<std::size_t>> GroupByPhysicalDevice(
        const std::vector<SourceDescriptor>& sources);

private:
    std::vector<SourceDescriptor> sources_;
    std::string selectedId_;
};

}  // namespace fpv
