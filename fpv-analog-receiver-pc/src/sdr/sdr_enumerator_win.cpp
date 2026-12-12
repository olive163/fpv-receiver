// SPDX-License-Identifier: GPL-3.0-or-later
// RTL-SDR dongle detection via SetupAPI. Works with any driver binding; the
// WinUSB check is advisory (Zadig). No libusb required for detection, so
// dongles always appear in the device list even in builds without librtlsdr.
#include "capture/capture_util_win.hpp"

#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"

#include <setupapi.h>
#include <windows.h>

#include <cwctype>
#include <string>
#include <vector>

namespace fpv {

namespace {

// GUID_DEVINTERFACE_USB_DEVICE (private copy avoids initguid/link collisions).
constexpr GUID kGuidInterfaceUsbDevice = {
    0xA5DCBF10, 0x6530, 0x11D2, {0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED}};

struct KnownDongle {
    const wchar_t* vid;
    const wchar_t* pid;
    const char* description;
};

constexpr KnownDongle kKnown[] = {
    {L"0bda", L"2838", "RTL2832U + R820T/R820T2 (RTL-SDR Blog V3, NESDR, generic)"},
    {L"0bda", L"2832", "RTL2832U DVB-T stick (FC0012/FC0013 tuner)"},
    {L"0bda", L"2839", "RTL2832U + R828D (RTL-SDR Blog V4)"},
};

std::string LowerCopy(std::wstring value) {
    for (auto& c : value) c = static_cast<wchar_t>(towlower(c));
    return WideToUtf8(value);
}

bool MatchDongle(const std::string& hardwareIds, const KnownDongle** outInfo) {
    for (const auto& known : kKnown) {
        const std::string tag = "vid_" + LowerCopy(known.vid) + "&pid_" + LowerCopy(known.pid);
        if (hardwareIds.find(tag) != std::string::npos) {
            if (outInfo) *outInfo = &known;
            return true;
        }
    }
    return false;
}

std::wstring ReadDeviceProperty(HDEVINFO info, SP_DEVINFO_DATA& data, DWORD property) {
    DWORD type = 0, needed = 0;
    SetupDiGetDeviceRegistryPropertyW(info, &data, property, &type, nullptr, 0, &needed);
    if (needed == 0) return {};
    std::vector<BYTE> buffer(needed);
    if (!SetupDiGetDeviceRegistryPropertyW(info, &data, property, &type, buffer.data(),
                                           needed, nullptr)) {
        return {};
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(buffer.data()));
}

}  // namespace

std::vector<SourceDescriptor> EnumerateRtlSdrDevices() {
    std::vector<SourceDescriptor> out;
    const HDEVINFO info = SetupDiGetClassDevsW(&kGuidInterfaceUsbDevice, nullptr, nullptr,
                                               DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (info == INVALID_HANDLE_VALUE) return out;

    SP_DEVINFO_DATA data{};
    data.cbSize = sizeof(data);
    for (DWORD index = 0; SetupDiEnumDeviceInfo(info, index, &data); ++index) {
        std::wstring ids = ReadDeviceProperty(info, data, SPDRP_HARDWAREID);
        // SPDRP_HARDWAREID is REG_MULTI_SZ: fold the entries into one string.
        std::string idsUtf8;
        for (const wchar_t* p = ids.c_str(); *p;) {
            idsUtf8 += LowerCopy(p);
            idsUtf8 += '\n';
            p += wcslen(p) + 1;
        }

        const KnownDongle* known = nullptr;
        if (!MatchDongle(idsUtf8, &known)) continue;

        // Interface path gives us a stable per-device id.
        std::wstring path;
        SP_DEVICE_INTERFACE_DATA ifData{};
        ifData.cbSize = sizeof(ifData);
        if (SetupDiEnumDeviceInterfaces(info, nullptr, &kGuidInterfaceUsbDevice, index,
                                        &ifData)) {
            DWORD needed = 0;
            SetupDiGetDeviceInterfaceDetailW(info, &ifData, nullptr, 0, &needed, nullptr);
            if (needed > 0) {
                std::vector<BYTE> buffer(needed);
                auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
                detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
                if (SetupDiGetDeviceInterfaceDetailW(info, &ifData, detail, needed, nullptr,
                                                     nullptr)) {
                    path = detail->DevicePath;
                }
            }
        }

        const std::wstring service = ReadDeviceProperty(info, data, SPDRP_SERVICE);
        const bool winUsb = _wcsicmp(service.c_str(), L"WinUSB") == 0 ||
                            _wcsicmp(service.c_str(), L"libusbK") == 0 ||
                            _wcsicmp(service.c_str(), L"libusb0") == 0;

        SourceDescriptor d;
        d.kind = SourceKind::RtlSdr;
        d.symbolicLink = WideToUtf8(path);
        d.id = "sdr:" + std::to_string(index);
        d.displayName = std::string("SDR: ") + (known ? known->description : "RTL2832U");
        d.driverNote = winUsb ? "WinUSB driver OK" : "WinUSB driver required (docs/SDR_SETUP.md)";
        d.sdrIndex = static_cast<int>(index);
        d.supportsStandardSwitch = false;
        d.formats = {};  // raw I/Q: no fixed video format
        out.push_back(std::move(d));
    }
    SetupDiDestroyDeviceInfoList(info);
    if (!out.empty()) {
        FPV_LOGI_C("sdr", "detected %zu RTL-SDR device(s)", out.size());
    }
    return out;
}

}  // namespace fpv
