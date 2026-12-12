// SPDX-License-Identifier: GPL-3.0-or-later
// Win32 window: message pump, hotkeys, borderless fullscreen, always-on-top,
// shell folder picker and USB device-change notifications. No windowing library.
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"

#include <dbt.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <shobjidl.h>
#include <windows.h>
#include <wrl/client.h>

#include <string>
#include <vector>

namespace fpv {

using Microsoft::WRL::ComPtr;

namespace {

constexpr const wchar_t* kClassName = L"FPVAnalogReceiverWindow";

std::string WideToUtf8Local(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 1 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

class Win32Window final : public IPlatformWindow {
public:
    bool Create(const WindowConfig& config) override {
        instance_ = GetModuleHandleW(nullptr);

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &Win32Window::WndProc;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(RGB(8, 10, 14));
        wc.lpszClassName = kClassName;
        RegisterClassExW(&wc);  // re-registration is harmless

        const DWORD style = WS_OVERLAPPEDWINDOW;
        RECT rect{0, 0, config.width, config.height};
        AdjustWindowRect(&rect, style, FALSE);

        hwnd_ = CreateWindowExW(0, kClassName, L"FPV Analog Receiver", style, CW_USEDEFAULT,
                                CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
                                nullptr, nullptr, instance_, this);
        if (!hwnd_) {
            FPV_LOGE_C("win32", "CreateWindowExW failed: %lu", GetLastError());
            return false;
        }
        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        SetAlwaysOnTop(config.alwaysOnTop);
        if (config.fullscreen) SetFullscreen(true);

        // Device arrival/removal without registering: broadcast messages are
        // enough to trigger a refresh of the source list.
        return true;
    }

    void PollEvents() override {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                shouldClose_ = true;
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    [[nodiscard]] std::vector<InputEvent> TakeEvents() override {
        std::vector<InputEvent> out;
        out.swap(events_);
        return out;
    }

    [[nodiscard]] bool ShouldClose() const override { return shouldClose_; }

    void GetSize(int& width, int& height) const override {
        RECT rect{};
        GetClientRect(hwnd_, &rect);
        width = rect.right - rect.left;
        height = rect.bottom - rect.top;
    }

    void SetFullscreen(bool on) override {
        if (on == fullscreen_) return;
        if (on) {
            savedPlacement_.length = sizeof(savedPlacement_);
            GetWindowPlacement(hwnd_, &savedPlacement_);
            savedStyle_ = GetWindowLongW(hwnd_, GWL_STYLE);
            SetWindowLongW(hwnd_, GWL_STYLE,
                           savedStyle_ & ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX |
                                           WS_MAXIMIZEBOX | WS_SYSMENU));
            const HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info{sizeof(info)};
            GetMonitorInfoW(monitor, &info);
            SetWindowPos(hwnd_, HWND_TOP, info.rcMonitor.left, info.rcMonitor.top,
                         info.rcMonitor.right - info.rcMonitor.left,
                         info.rcMonitor.bottom - info.rcMonitor.top,
                         SWP_FRAMECHANGED | SWP_NOACTIVATE);
            fullscreen_ = true;
        } else {
            SetWindowLongW(hwnd_, GWL_STYLE, savedStyle_ | WS_OVERLAPPEDWINDOW);
            SetWindowPlacement(hwnd_, &savedPlacement_);
            SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER |
                             SWP_FRAMECHANGED);
            fullscreen_ = false;
        }
    }

    [[nodiscard]] bool IsFullscreen() const override { return fullscreen_; }

    void SetAlwaysOnTop(bool on) override {
        SetWindowPos(hwnd_, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    void SetTitle(const std::string& title) override {
        const int n = MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, nullptr, 0);
        std::wstring wide(n > 1 ? n - 1 : 0, L'\0');
        if (n > 1) MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, wide.data(), n);
        SetWindowTextW(hwnd_, wide.c_str());
    }

    [[nodiscard]] void* NativeHandle() const override { return hwnd_; }

    [[nodiscard]] bool PickFolder(std::string& outPath) override {
        IFileOpenDialog* raw = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&raw))) ||
            !raw) {
            return false;
        }
        ComPtr<IFileOpenDialog> dialog;
        dialog.Attach(raw);
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        if (dialog->Show(hwnd_) != S_OK) return false;

        IShellItem* itemRaw = nullptr;
        if (FAILED(dialog->GetResult(&itemRaw)) || !itemRaw) return false;
        ComPtr<IShellItem> item;
        item.Attach(itemRaw);

        PWSTR path = nullptr;
        if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) || !path) return false;
        outPath = WideToUtf8Local(path);
        CoTaskMemFree(path);
        return true;
    }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        Win32Window* self = nullptr;
        if (msg == WM_NCCREATE) {
            const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<Win32Window*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        // ImGui wants mouse/keyboard first; our hotkeys still fire below unless
        // the user is typing into a text field.
        if (ImGui::GetCurrentContext() &&
            ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) {
            if (ImGui::GetIO().WantCaptureKeyboard) {
                return true;
            }
        }

        switch (msg) {
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN: {
                if (!self) break;
                InputEvent ev;
                ev.type = InputType::Key;
                ev.key.key = static_cast<int>(wParam);
                ev.key.ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                ev.key.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                ev.key.alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
                self->events_.push_back(ev);
                return 0;
            }
            case WM_SIZE: {
                if (!self || wParam == SIZE_MINIMIZED) break;
                InputEvent ev;
                ev.type = InputType::Resize;
                ev.width = static_cast<int>(LOWORD(lParam));
                ev.height = static_cast<int>(HIWORD(lParam));
                self->events_.push_back(ev);
                break;
            }
            case WM_DEVICECHANGE: {
                if (!self) break;
                const auto reason = static_cast<int>(wParam);
                if (reason == DBT_DEVNODES_CHANGED || reason == DBT_DEVICEARRIVAL ||
                    reason == DBT_DEVICEREMOVECOMPLETE) {
                    InputEvent ev;
                    ev.type = InputType::DeviceChange;
                    self->events_.push_back(ev);
                }
                break;
            }
            case WM_CLOSE:
                if (self) self->shouldClose_ = true;
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                if (self) self->shouldClose_ = true;
                PostQuitMessage(0);
                return 0;
            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    bool shouldClose_ = false;
    bool fullscreen_ = false;
    DWORD savedStyle_ = WS_OVERLAPPEDWINDOW;
    WINDOWPLACEMENT savedPlacement_{};
    std::vector<InputEvent> events_;
};

}  // namespace

WindowPtr CreateWin32Window() { return std::make_unique<Win32Window>(); }

}  // namespace fpv
