// SPDX-License-Identifier: GPL-3.0-or-later
// Dear ImGui interface: device list, video settings, recording, OSD overlay.
// The Cyrillic-capable font comes from C:\Windows\Fonts (Segoe UI) at runtime,
// so the portable zip stays tiny and no font file is redistributed.
#include "fpv/core/frame_format.hpp"
#include "fpv/core/i18n.hpp"
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"
#include "fpv/version.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>
#include <windows.h>

#include <cstdio>
#include <string>

namespace fpv {

namespace {

class ImGuiUi final : public IUi {
public:
    void Init() override {
        ImGuiIO& io = ImGui::GetIO();
        wchar_t winDir[MAX_PATH] = L"";
        GetWindowsDirectoryW(winDir, MAX_PATH);
        const std::string segoe = WideToUtf8Local(std::wstring(winDir) + L"\\Fonts\\segoeui.ttf");
        ImFont* font = io.Fonts->AddFontFromFileTTF(segoe.c_str(), 16.0f, nullptr,
                                                    io.Fonts->GetGlyphRangesCyrillic());
        if (!font) {
            io.Fonts->AddFontDefault();  // ASCII-only fallback
        }
    }

    void Draw(const UiState& state, UiCommands& out) override {
        out.settings = state.settings;
        Settings& s = out.settings;
        const Language lang = s.language;
        bool changed = false;

        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu(Tr(Str::LanguageLabel, lang))) {
                if (ImGui::MenuItem("Русский", nullptr, s.language == Language::Russian)) {
                    s.language = Language::Russian;
                    changed = true;
                }
                if (ImGui::MenuItem("English", nullptr, s.language == Language::English)) {
                    s.language = Language::English;
                    changed = true;
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem(s.fullscreen ? "Windowed (F11)" : Tr(Str::Fullscreen, lang))) {
                out.action = Action::ToggleFullscreen;
            }
            if (ImGui::MenuItem(Tr(Str::Quit, lang))) out.action = Action::Quit;
            ImGui::EndMainMenuBar();
        }

        ImGui::SetNextWindowPos(ImVec2(12, 34), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(460, 520), ImGuiCond_FirstUseEver);
        ImGui::Begin(Tr(Str::AppTitle, lang), nullptr, ImGuiWindowFlags_NoCollapse);

        ImGui::TextWrapped("%s", state.status.c_str());
        ImGui::Separator();
        ImGui::Text("%s: %.1f   %s: %s   dropped: %llu", Tr(Str::Fps, lang), state.fps,
                    Tr(Str::VideoStandard, lang),
                    std::string(VideoStandardShort(state.standard)).c_str(),
                    static_cast<unsigned long long>(state.framesDropped));

        if (ImGui::BeginTabBar("tabs")) {
            if (ImGui::BeginTabItem(Tr(Str::TabDevices, lang))) {
                DrawDevices(state, out, lang);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Tr(Str::TabVideo, lang))) {
                DrawVideoTab(state, s, changed, lang);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Tr(Str::TabRecord, lang))) {
                DrawRecordTab(state, s, out, changed, lang);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Tr(Str::TabAbout, lang))) {
                DrawAbout(state, lang);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();

        if (s.showOsd) DrawOsd(state, lang);
        out.settingsChanged = changed;
    }

    void Shutdown() override {}

private:
    static std::string WideToUtf8Local(const std::wstring& value) {
        if (value.empty()) return {};
        const int n =
            WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string out(n > 1 ? n - 1 : 0, '\0');
        if (n > 1) {
            WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, out.data(), n, nullptr, nullptr);
        }
        return out;
    }

    void DrawDevices(const UiState& state, UiCommands& out, Language lang) {
        if (ImGui::Button(Tr(Str::Refresh, lang))) out.refreshDevices = true;
        ImGui::SameLine();
        ImGui::TextDisabled("%s: %zu", Tr(Str::Sources, lang), state.sources.size());
        ImGui::BeginChild("device-list", ImVec2(0, 300), true);
        for (const auto& d : state.sources) {
            const bool selected = d.id == state.selectedId;
            const std::string label = d.displayName + "##" + d.id;
            if (ImGui::Selectable(label.c_str(), selected)) out.selectSourceId = d.id;
            if (ImGui::IsItemHovered() && !d.driverNote.empty()) {
                ImGui::SetTooltip("%s", d.driverNote.c_str());
            }
            if (selected) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", ToString(d.kind));
            }
        }
        if (state.sources.empty()) {
            ImGui::TextDisabled("%s", Tr(Str::NoDevices, lang));
            ImGui::TextWrapped("%s", Tr(Str::NoDevicesHint, lang));
        }
        ImGui::EndChild();
        if (state.sdrBuild && !state.sdrStreamingAvailable) {
            ImGui::TextWrapped("%s", Tr(Str::SdrNotBuilt, lang));
        }
    }

    void DrawVideoTab(const UiState& state, Settings& s, bool& changed, Language lang) {
        if (ImGui::BeginCombo(Tr(Str::VideoStandard, lang),
                              std::string(ToString(s.standard)).c_str())) {
            for (VideoStandard v : {VideoStandard::Auto, VideoStandard::PAL,
                                    VideoStandard::NTSC, VideoStandard::SECAM}) {
                const bool selected = s.standard == v;
                if (ImGui::Selectable(ToString(v), selected)) {
                    s.standard = v;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }

        const SourceDescriptor* device = nullptr;
        for (const auto& d : state.sources) {
            if (d.id == state.selectedId) device = &d;
        }
        std::string current = Tr(Str::DeviceDefault, lang);
        if (s.width && s.height) {
            current = std::to_string(s.width) + "x" + std::to_string(s.height);
        }
        if (ImGui::BeginCombo(Tr(Str::Resolution, lang), current.c_str())) {
            if (ImGui::Selectable(Tr(Str::DeviceDefault, lang), s.width == 0)) {
                s.width = s.height = 0;
                changed = true;
            }
            if (device) {
                for (const auto& f : device->formats) {
                    const std::string label = f.ToString();
                    const bool selected = s.width == f.width && s.height == f.height;
                    if (ImGui::Selectable(label.c_str(), selected)) {
                        s.width = f.width;
                        s.height = f.height;
                        changed = true;
                    }
                }
            }
            ImGui::EndCombo();
        }

        int buffer = static_cast<int>(s.bufferFrames);
        if (ImGui::SliderInt(Tr(Str::BufferFrames, lang), &buffer, 1, 8)) {
            s.bufferFrames = static_cast<std::uint32_t>(buffer);
            changed = true;
        }
        if (ImGui::Checkbox(Tr(Str::Mirror, lang), &s.mirror)) changed = true;

        int rotation = s.rotation / 90;
        if (ImGui::SliderInt(Tr(Str::Rotation, lang), &rotation, 0, 3, "%d x 90°")) {
            s.rotation = rotation * 90;
            changed = true;
        }
        if (ImGui::Checkbox(Tr(Str::SideBySide, lang), &s.sideBySide)) changed = true;
        if (ImGui::Checkbox(Tr(Str::AlwaysOnTop, lang), &s.alwaysOnTop)) changed = true;
        if (ImGui::Checkbox(Tr(Str::ShowOsd, lang), &s.showOsd)) changed = true;

        if (device && !device->supportsStandardSwitch &&
            s.standard != VideoStandard::Auto) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.2f, 1.0f));
            ImGui::TextWrapped("%s", Tr(Str::StandardSwitchHint, lang));
            ImGui::PopStyleColor();
        }
        if (state.sdrBuild) ImGui::TextWrapped("%s", Tr(Str::CpuWarning, lang));
    }

    void DrawRecordTab(const UiState& state, Settings& s, UiCommands& out, bool& changed,
                       Language lang) {
        ImGui::Text("%s", Tr(Str::RecordFolder, lang));
        ImGui::InputText("##folder", &s.recordDir);  // ui->settings copy
        changed = changed || ImGui::IsItemEdited();
        ImGui::SameLine();
        if (ImGui::Button(Tr(Str::Browse, lang))) out.browseFolder = true;

        if (state.recording) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.15f, 0.15f, 1.0f));
            if (ImGui::Button(Tr(Str::RecordStop, lang), ImVec2(-1, 0))) {
                out.action = Action::ToggleRecord;
            }
            ImGui::PopStyleColor();
            ImGui::TextWrapped("%s", state.recordPath.c_str());
        } else {
            if (ImGui::Button(Tr(Str::RecordStart, lang), ImVec2(-1, 0))) {
                out.action = Action::ToggleRecord;
            }
        }

        int bitrate = static_cast<int>(s.bitrateKbps);
        if (ImGui::SliderInt("kbps", &bitrate, 500, 30000)) {
            s.bitrateKbps = static_cast<std::uint32_t>(bitrate);
            changed = true;
        }
        if (ImGui::Checkbox("AAC / audio", &s.recordAudio)) changed = true;
    }

    void DrawAbout(const UiState& state, Language lang) {
        ImGui::TextWrapped("%s", Tr(Str::AboutText, lang));
        ImGui::Text("v%s", FPV_VERSION_STRING);
        ImGui::Separator();
        ImGui::TextDisabled("%s:", Tr(Str::Hotkeys, lang));
        ImGui::BulletText("%s", Tr(Str::HotkeyFullscreen, lang));
        ImGui::BulletText("%s", Tr(Str::HotkeyRecord, lang));
        ImGui::BulletText("%s", Tr(Str::HotkeyScreenshot, lang));
        ImGui::BulletText("%s", Tr(Str::HotkeyNextSource, lang));
        ImGui::Separator();
        ImGui::TextDisabled("H.264: %s", state.hardwareH264 ? "hardware encoder present"
                                                           : "software encoder (inbox MFT)");
        if (state.sdrBuild) {
            ImGui::TextDisabled("RTL-SDR: %s",
                                state.sdrStreamingAvailable ? "streaming enabled"
                                                            : "detection only");
        }
        ImGui::Separator();
        ImGui::TextDisabled("log");
        ImGui::BeginChild("log", ImVec2(0, 140), true);
        for (const auto& line : state.logTail) {
            ImGui::TextUnformatted(line.c_str());
        }
        ImGui::EndChild();
    }

    void DrawOsd(const UiState& state, Language lang) {
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        char line[256];
        std::snprintf(line, sizeof(line), "%s  %.1f %s  %s", state.activeFormat.ToString().c_str(),
                      state.fps, Tr(Str::Fps, lang),
                      std::string(VideoStandardShort(state.standard)).c_str());
        draw->AddText(ImVec2(13, 61), IM_COL32(0, 0, 0, 200), line);
        draw->AddText(ImVec2(12, 60), IM_COL32(255, 255, 255, 255), line);

        char line2[128];
        if (state.signal >= 0.0f) {
            std::snprintf(line2, sizeof(line2), "%s %.0f%%", Tr(Str::Signal, lang),
                          state.signal * 100.0f);
        } else {
            std::snprintf(line2, sizeof(line2), "%s", Tr(Str::NotAvailable, lang));
        }
        draw->AddText(ImVec2(13, 81), IM_COL32(0, 0, 0, 200), line2);
        draw->AddText(ImVec2(12, 80), IM_COL32(200, 230, 255, 255), line2);

        if (state.recording) {
            const char* rec = "REC";
            draw->AddText(ImVec2(13, 101), IM_COL32(0, 0, 0, 200), rec);
            draw->AddCircleFilled(ImVec2(12, 110), 5.0f, IM_COL32(255, 40, 40, 255));
            draw->AddText(ImVec2(26, 100), IM_COL32(255, 60, 60, 255), rec);
        }
    }
};

}  // namespace

UiPtr CreateImGuiUi() { return std::make_unique<ImGuiUi>(); }

}  // namespace fpv
