// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/source_selector.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace fpv {

void SourceSelector::SetSources(std::vector<SourceDescriptor> sources) {
    sources_ = Dedupe(std::move(sources));
    if (!FindById(selectedId_)) selectedId_.clear();
}

const SourceDescriptor* SourceSelector::FindById(std::string_view id) const {
    if (id.empty()) return nullptr;
    for (const auto& s : sources_) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

const SourceDescriptor* SourceSelector::Selected() const { return FindById(selectedId_); }

bool SourceSelector::Select(std::string_view id) {
    if (!FindById(id)) return false;
    selectedId_ = std::string(id);
    return true;
}

std::string SourceSelector::Preferred(const std::string& rememberedId,
                                      CaptureBackend preferred) const {
    if (!rememberedId.empty() && FindById(rememberedId)) return rememberedId;
    if (sources_.empty()) return {};

    SourceKind wanted = SourceKind::Unknown;
    if (preferred == CaptureBackend::MediaFoundation) wanted = SourceKind::MediaFoundation;
    else if (preferred == CaptureBackend::DirectShow) wanted = SourceKind::DirectShow;
    else if (preferred == CaptureBackend::Mock) wanted = SourceKind::Mock;

    if (wanted != SourceKind::Unknown) {
        for (const auto& s : sources_) {
            if (s.kind == wanted) return s.id;
        }
        // Preferred backend missing: fall through to the generic priority below
        // rather than refusing to show any video at all.
    }

    // Priority when the exact preference is unavailable: Media Foundation (UVC
    // class driver, lowest latency), then DirectShow (legacy EasyCap fallback),
    // then the demo generator. The RTL-SDR source is only opened on request:
    // it is an experimental I/Q path, not a normal video device.
    const SourceKind priority[] = {SourceKind::MediaFoundation, SourceKind::DirectShow,
                                   SourceKind::Mock, SourceKind::RtlSdr};
    for (SourceKind kind : priority) {
        for (const auto& s : sources_) {
            if (s.kind == kind) return s.id;
        }
    }
    return sources_.front().id;
}

void SourceSelector::SelectPreferred(const std::string& rememberedId, CaptureBackend preferred) {
    selectedId_ = Preferred(rememberedId, preferred);
}

std::string SourceSelector::Cycle(int direction) {
    if (sources_.empty()) {
        selectedId_.clear();
        return selectedId_;
    }
    std::size_t index = 0;
    bool found = false;
    for (std::size_t i = 0; i < sources_.size(); ++i) {
        if (sources_[i].id == selectedId_) {
            index = i;
            found = true;
            break;
        }
    }
    if (!found) {
        index = direction >= 0 ? 0 : sources_.size() - 1;
    } else {
        const long long n = static_cast<long long>(sources_.size());
        long long next = (static_cast<long long>(index) + direction) % n;
        if (next < 0) next += n;
        index = static_cast<std::size_t>(next);
    }
    selectedId_ = sources_[index].id;
    return selectedId_;
}

std::vector<SourceDescriptor> SourceSelector::Dedupe(std::vector<SourceDescriptor> sources) {
    std::unordered_set<std::string> seen;
    std::vector<SourceDescriptor> out;
    out.reserve(sources.size());
    for (auto& s : sources) {
        if (!s.Valid()) continue;
        if (seen.insert(s.id).second) out.push_back(std::move(s));
    }
    return out;
}

std::string SourceSelector::UsbKey(std::string_view symbolicLink) {
    std::string s(symbolicLink);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    auto readHex4 = [&](std::string_view tag) -> std::string {
        const auto pos = s.find(tag);
        if (pos == std::string::npos || pos + tag.size() + 4 > s.size()) return {};
        std::string v = s.substr(pos + tag.size(), 4);
        for (char c : v) {
            if (!std::isxdigit(static_cast<unsigned char>(c))) return {};
        }
        return v;
    };
    const std::string vid = readHex4("vid_");
    const std::string pid = readHex4("pid_");
    if (vid.empty() || pid.empty()) return {};
    return "vid_" + vid + "&pid_" + pid;
}

std::vector<std::vector<std::size_t>> SourceSelector::GroupByPhysicalDevice(
    const std::vector<SourceDescriptor>& sources) {
    std::vector<std::vector<std::size_t>> groups;
    std::unordered_map<std::string, std::size_t> byKey;
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const std::string key = UsbKey(sources[i].symbolicLink);
        if (key.empty()) {
            groups.push_back({i});
            continue;
        }
        const auto it = byKey.find(key);
        if (it == byKey.end()) {
            byKey.emplace(key, groups.size());
            groups.push_back({i});
        } else {
            groups[it->second].push_back(i);
        }
    }
    return groups;
}

}  // namespace fpv
