// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/app/application.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/i18n.hpp"
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"
#include "fpv/video/decoder.hpp"
#include "fpv/version.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <thread>

namespace fpv {

namespace {

std::string TimeStamp() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tm);
    return buf;
}

}  // namespace

int Application::Run(const CliOptions& cli) {
    cli_ = cli;
    services_ = &Services();
    root_ = PortableRoot();
    settingsPath_ = cli_.settingsPath.empty()
                        ? (std::filesystem::path(root_) / "settings.ini").string()
                        : cli_.settingsPath;
    settings_ = cli_.noConfig ? Settings{} : Settings::Load(settingsPath_);

    const std::string effectiveLogLevel =
        cli_.logLevel.empty() ? settings_.logLevel : cli_.logLevel;
    Logger::Instance().Init((std::filesystem::path(root_) / "fpv-analog-receiver.log").string(),
                            LogLevelFromString(effectiveLogLevel), true);
    FPV_LOGI("starting %s v%s [%s]", FPV_PRODUCT_NAME, FPV_VERSION_STRING, services_->name);
    for (const auto& e : cli_.errors) FPV_LOGE("%s", e.c_str());

    if (cli_.help) {
        std::fputs(UsageText().c_str(), stdout);
        Logger::Instance().Shutdown();
        return cli_.errors.empty() ? 0 : 2;
    }
    if (cli_.version) {
        std::printf("%s %s\n", FPV_PRODUCT_NAME, FPV_VERSION_STRING);
        Logger::Instance().Shutdown();
        return 0;
    }

    if (!cli_.format.empty()) {
        FrameFormat f;
        if (!ParseFormatString(cli_.format, f)) {
            FPV_LOGE("invalid --format value: %s", cli_.format.c_str());
            status_ = "invalid --format value";
        } else {
            forcedFormat_ = f;
        }
    }
    if (cli_.demo) settings_.backend = CaptureBackend::Mock;
    if (!cli_.deviceId.empty()) settings_.deviceId = cli_.deviceId;

    jpegDecoder_ = MakePlatformJpegDecoder();
    hardwareH264_ = HardwareH264Available();
    FPV_LOGD("hardware H.264 encoder available: %s", hardwareH264_ ? "yes" : "no");

    auto sources = cli_.demo ? EnumerateMockSources() : services_->EnumerateSources();
    selector_.SetSources(std::move(sources));
    FPV_LOGI("enumerated %zu source(s)", selector_.Count());

    if (cli_.listDevices) {
        PrintDevices();
        Logger::Instance().Shutdown();
        return 0;
    }

    // --headless always uses the window-less services, even on Windows.
    if (cli_.headless) {
        window_ = CreateMockWindow();
        renderer_ = CreateNullRenderer();
        ui_ = CreateConsoleUi();
    } else {
        window_ = services_->CreateWindow();
        renderer_ = services_->CreateRenderer();
        ui_ = services_->CreateUi();
    }

    WindowConfig wc;
    wc.fullscreen = settings_.fullscreen;
    wc.alwaysOnTop = settings_.alwaysOnTop;
    if (!window_->Create(wc)) {
        FPV_LOGE("failed to create the main window");
        return 1;
    }
    int w = 0, h = 0;
    window_->GetSize(w, h);
    if (!renderer_->Init(window_->NativeHandle(), w, h)) {
        FPV_LOGE("failed to initialise the renderer");
        return 1;
    }
    ui_->Init();

    queue_ = std::make_unique<FrameQueue>(settings_.bufferFrames);
    if (!selector_.Select(settings_.deviceId)) {
        selector_.SelectPreferred({}, settings_.backend);
    }
    if (!OpenSource(selector_.SelectedId())) {
        FPV_LOGW("no source could be opened; the UI will remain available for selection");
    }

    running_ = true;
    auto fpsWindowStart = std::chrono::steady_clock::now();
    FPV_LOGI("entering main loop");

    while (running_ && !window_->ShouldClose()) {
        window_->PollEvents();
        for (const auto& ev : window_->TakeEvents()) {
            switch (ev.type) {
                case InputType::Key: {
                    const Action a = hotkeys_.Match(ev.key);
                    if (a != Action::None) HandleAction(a);
                    break;
                }
                case InputType::Resize: renderer_->Resize(ev.width, ev.height); break;
                case InputType::DeviceChange: RefreshDevices(); break;
                case InputType::Close: running_ = false; break;
            }
        }

        renderer_->BeginFrame();
        renderer_->Clear(0.02f, 0.025f, 0.035f);

        Frame frame;
        if (queue_->Pop(frame, cli_.headless ? 20 : 0)) {
            ConverterOptions opts;
            opts.jpeg = jpegDecoder_;
            if (ConvertToBgra(frame, bgra_, bgraStride_, opts)) {
                lastFormat_ = frame.format;
                std::uint32_t outW = frame.format.width;
                std::uint32_t outH = frame.format.height;
                if (bgraStride_ >= 4) {
                    outW = bgraStride_ / 4;
                    outH = static_cast<std::uint32_t>(bgra_.size() / bgraStride_);
                }
                renderer_->UploadFrame(bgra_.data(), outW, outH, bgraStride_);
                ++framesRendered_;
                ++fpsFrames_;
                if (recorder_ && recorder_->IsRecording()) {
                    recorder_->WriteFrame(bgra_.data(), outW, outH, bgraStride_,
                                          frame.timestampUs);
                } else if (pendingRecord_) {
                    EnsureRecording(outW, outH);
                }
            } else {
                status_ = "frame conversion failed (" + frame.format.ToString() + ")";
                FPV_LOGW("%s", status_.c_str());
            }
        }

        DrawParams params;
        params.mirror = settings_.mirror;
        params.rotation = settings_.rotation;
        params.sideBySide = settings_.sideBySide;
        renderer_->DrawVideo(params);

        UiCommands cmds;
        ui_->Draw(MakeState(), cmds);
        renderer_->EndFrame();
        ApplyCommands(cmds);

        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration<double>(now - fpsWindowStart).count();
        if (elapsed >= 1.0) {
            fps_ = static_cast<double>(fpsFrames_) / elapsed;
            fpsFrames_ = 0;
            fpsWindowStart = now;
        }

        if (cli_.maxFrames != 0 && framesRendered_ >= cli_.maxFrames) running_ = false;
        if (cli_.headless) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    FPV_LOGI("shutting down: %llu frames rendered",
             static_cast<unsigned long long>(framesRendered_));
    if (recorder_) recorder_->Stop();
    if (source_) source_->Stop();
    ui_->Shutdown();
    renderer_->Shutdown();

    settings_.deviceId = selector_.SelectedId();
    if (!cli_.noConfig) {
        if (!settings_.Save(settingsPath_)) FPV_LOGW("could not save settings to %s", settingsPath_.c_str());
    }
    std::printf("Done: %llu frames, %.1f fps avg, dropped=%llu\n",
                static_cast<unsigned long long>(framesRendered_), fps_,
                static_cast<unsigned long long>(queue_->Dropped()));
    Logger::Instance().Shutdown();
    return 0;
}

bool Application::OpenSource(const std::string& id) {
    if (source_) {
        source_->Stop();
        source_.reset();
    }
    if (id.empty() || !selector_.Select(id)) {
        status_ = Tr(Str::NoDevices, settings_.language);
        return false;
    }
    const SourceDescriptor* device = selector_.Selected();
    if (!device) return false;

    queue_->Clear();
    source_ = services_->CreateSource(*device);

    CaptureConfig cfg;
    cfg.requested = forcedFormat_;
    if (!cfg.requested.Valid() && settings_.width != 0 && settings_.height != 0) {
        const int idx = SelectBestFormat(device->formats, settings_.width, settings_.height,
                                         0.0);
        if (idx >= 0) cfg.requested = device->formats[static_cast<std::size_t>(idx)];
    }
    cfg.standard = settings_.standard;
    cfg.bufferFrames = settings_.bufferFrames;
    cfg.iqDumpPath = cli_.iqDumpPath;

    if (!source_->Start(*device, cfg, *queue_)) {
        status_ = source_->Status();
        FPV_LOGE_C("capture", "open failed: %s", status_.c_str());
        return false;
    }
    if (settings_.standard != VideoStandard::Auto &&
        !source_->ApplyStandard(settings_.standard)) {
        status_ = Tr(Str::StandardSwitchHint, settings_.language);
        FPV_LOGW("%s", status_.c_str());
    } else {
        status_ = std::string(Tr(Str::StatusConnected, settings_.language)) + ": " +
                  device->displayName;
    }
    FPV_LOGI_C("capture", "opened %s (%s)", device->id.c_str(),
               source_->ActiveFormat().ToString().c_str());
    return true;
}

void Application::RefreshDevices() {
    if (source_) {
        source_->Stop();
        source_.reset();
    }
    auto sources = cli_.demo ? EnumerateMockSources() : services_->EnumerateSources();
    const std::string remembered = selector_.SelectedId();
    selector_.SetSources(std::move(sources));
    selector_.SelectPreferred(remembered, settings_.backend);
    OpenSource(selector_.SelectedId());
}

void Application::HandleAction(Action action) {
    switch (action) {
        case Action::ToggleFullscreen:
            settings_.fullscreen = !settings_.fullscreen;
            window_->SetFullscreen(settings_.fullscreen);
            break;
        case Action::ToggleRecord: ToggleRecording(); break;
        case Action::Screenshot: TakeScreenshot(); break;
        case Action::NextSource: OpenSource(selector_.Cycle(1)); break;
        case Action::PrevSource: OpenSource(selector_.Cycle(-1)); break;
        case Action::ToggleOsd: settings_.showOsd = !settings_.showOsd; break;
        case Action::ToggleAlwaysOnTop:
            settings_.alwaysOnTop = !settings_.alwaysOnTop;
            window_->SetAlwaysOnTop(settings_.alwaysOnTop);
            break;
        case Action::RefreshDevices: RefreshDevices(); break;
        case Action::Quit: running_ = false; break;
        case Action::None: break;
    }
}

void Application::ApplyCommands(const UiCommands& cmds) {
    if (cmds.settingsChanged) {
        settings_ = cmds.settings;
        ApplySettings();
    }
    if (cmds.browseFolder) {
        std::string folder;
        if (window_->PickFolder(folder)) settings_.recordDir = folder;
    }
    if (cmds.refreshDevices) RefreshDevices();
    if (!cmds.selectSourceId.empty()) OpenSource(cmds.selectSourceId);
    if (cmds.action != Action::None) HandleAction(cmds.action);
}

void Application::ApplySettings() {
    queue_->SetCapacity(settings_.bufferFrames);
    window_->SetAlwaysOnTop(settings_.alwaysOnTop);
    window_->SetFullscreen(settings_.fullscreen);
    if (source_ && settings_.standard != VideoStandard::Auto) {
        if (!source_->ApplyStandard(settings_.standard)) {
            status_ = Tr(Str::StandardSwitchHint, settings_.language);
        }
    }
}

void Application::ToggleRecording() {
    if (recorder_ && recorder_->IsRecording()) {
        recorder_->Stop();
        recorder_.reset();
        pendingRecord_ = false;
        status_ = std::string(Tr(Str::RecordStop, settings_.language)) + ": " + recordPath_;
        FPV_LOGI_C("record", "stopped");
        return;
    }
    pendingRecord_ = true;
    status_ = Tr(Str::StatusOpening, settings_.language);
    FPV_LOGI_C("record", "armed (will start on the next frame)");
}

void Application::EnsureRecording(std::uint32_t width, std::uint32_t height) {
    pendingRecord_ = false;
    recorder_ = services_->CreateRecorder();
    RecordConfig rc;
    rc.path = MakeRecordingPath(settings_.recordDir);
    rc.width = width;
    rc.height = height;
    rc.fps = fps_ > 1.0 ? fps_ : 25.0;
    rc.bitrateKbps = settings_.bitrateKbps;
    const SourceDescriptor* dev = selector_.Selected();
    rc.withAudio = settings_.recordAudio && dev && dev->hasAudio;
    if (!recorder_->Start(rc)) {
        status_ = recorder_->LastError();
        FPV_LOGE_C("record", "%s", status_.c_str());
        recorder_.reset();
        return;
    }
    recordPath_ = rc.path;
    status_ = std::string(Tr(Str::Recording, settings_.language)) + ": " + rc.path;
    FPV_LOGI_C("record", "started %s (%ux%u, audio=%d)", rc.path.c_str(), width, height,
               rc.withAudio ? 1 : 0);
}

void Application::TakeScreenshot() {
    if (bgra_.empty() || bgraStride_ < 4) return;
    const std::uint32_t width = bgraStride_ / 4;
    const std::uint32_t height = static_cast<std::uint32_t>(bgra_.size() / bgraStride_);
    const std::string path =
        (std::filesystem::path(root_) / "screenshots" / ("fpv_" + TimeStamp() + ".png"))
            .string();
    if (SaveScreenshot(path, bgra_.data(), width, height, bgraStride_)) {
        status_ = "PNG: " + path;
        FPV_LOGI_C("capture", "screenshot saved: %s", path.c_str());
    } else {
        status_ = "screenshot failed";
        FPV_LOGE_C("capture", "could not write %s", path.c_str());
    }
}

UiState Application::MakeState() const {
    UiState s;
    s.sources = selector_.Sources();
    s.selectedId = selector_.SelectedId();
    s.activeFormat = source_ ? source_->ActiveFormat() : lastFormat_;
    s.standard = settings_.standard;
    s.fps = fps_;
    s.signal = source_ ? source_->SignalLevel() : -1.0f;
    s.framesRendered = framesRendered_;
    s.framesDropped = queue_->Dropped();
    s.recording = recorder_ && recorder_->IsRecording();
    s.recordPath = recordPath_;
    s.status = status_;
    s.logTail = Logger::Instance().Tail(12);
    s.settings = settings_;
    s.sdrStreamingAvailable = services_->sdrStreamingAvailable;
    s.hardwareH264 = hardwareH264_;
    s.sdrBuild = services_->sdrBuild;
    return s;
}

void Application::PrintDevices() {
    std::printf("%-10s %-18s %-46s %-8s %s\n", "KIND", "ID", "NAME", "FORMATS", "NOTE");
    for (const auto& d : selector_.Sources()) {
        std::printf("%-10s %-18s %-46s %-8zu %s\n", ToString(d.kind), d.id.c_str(),
                    d.displayName.c_str(), d.formats.size(), d.driverNote.c_str());
        for (const auto& f : d.formats) std::printf("           - %s\n", f.ToString().c_str());
    }
    if (selector_.Count() == 0) std::puts("(no devices found)");
}

}  // namespace fpv
