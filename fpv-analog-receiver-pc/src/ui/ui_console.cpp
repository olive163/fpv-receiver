// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/platform/factories.hpp"

#include "fpv/core/frame_format.hpp"

#include <cstdio>

namespace fpv {
namespace {

/// Text UI for --headless / CI: proves the whole pipeline runs without a GPU.
class ConsoleUi final : public IUi {
public:
    void Init() override {}
    void Draw(const UiState& state, UiCommands&) override {
        if (state.framesRendered == lastPrinted_ || state.framesRendered % 25 != 0) return;
        lastPrinted_ = state.framesRendered;
        std::printf("[%s] %s  %.1f fps  frames=%llu  dropped=%llu  signal=%s  rec=%s\n",
                    state.status.c_str(), state.activeFormat.ToString().c_str(), state.fps,
                    static_cast<unsigned long long>(state.framesRendered),
                    static_cast<unsigned long long>(state.framesDropped),
                    state.signal >= 0.0f ? "available" : "n/a",
                    state.recording ? "on" : "off");
        std::fflush(stdout);
    }
    void Shutdown() override {}

private:
    std::uint64_t lastPrinted_ = 0;
};

}  // namespace

UiPtr CreateConsoleUi() { return std::make_unique<ConsoleUi>(); }

}  // namespace fpv
