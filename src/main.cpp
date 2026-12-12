// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/app/application.hpp"
#include "fpv/core/cli.hpp"
#include "fpv/core/log.hpp"
#include "fpv/version.hpp"

#include <cstdio>

#ifdef _WIN32
#include <mfapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <windows.h>

#include <cwchar>
#include <vector>
#endif

#ifdef _WIN32
namespace {

bool NeedsConsole(const fpv::CliOptions& o, const std::vector<const wchar_t*>& args) {
    if (o.help || o.version || o.listDevices || o.headless) return true;
    for (const wchar_t* a : args) {
        if (a && (wcscmp(a, L"--log-level=debug") == 0 || wcscmp(a, L"--dump-iq") == 0)) {
            return true;
        }
    }
    return false;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();

    int argc = 0;
    LPWSTR* raw = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<const wchar_t*> argv;
    if (raw) {
        for (int i = 0; i < argc; ++i) argv.push_back(raw[i]);
    }

    const fpv::CliOptions cli = fpv::ParseCommandLineWide(
        static_cast<int>(argv.size()), argv.data());

    if (NeedsConsole(cli, argv)) {
        AllocConsole();
        FILE* unused = nullptr;
        freopen_s(&unused, "CONOUT$", "w", stdout);
        freopen_s(&unused, "CONOUT$", "w", stderr);
        SetConsoleOutputCP(CP_UTF8);
    }

    const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED |
                                                  COINIT_DISABLE_OLE1DDE);
    const HRESULT mf = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(mf)) {
        FPV_LOGE("MFStartup failed: 0x%08lX (Media Foundation capture unavailable)",
                 static_cast<unsigned long>(mf));
    }

    fpv::Application app;
    const int result = app.Run(cli);

    if (SUCCEEDED(mf)) MFShutdown();
    if (SUCCEEDED(co) || co == RPC_E_CHANGED_MODE) CoUninitialize();
    if (raw) LocalFree(raw);
    return result;
}

#else

int main(int argc, char** argv) {
    const fpv::CliOptions cli = fpv::ParseCommandLine(argc, argv);
    fpv::Application app;
    return app.Run(cli);
}

#endif
