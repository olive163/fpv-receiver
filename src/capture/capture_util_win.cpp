// SPDX-License-Identifier: GPL-3.0-or-later
#include "capture/capture_util_win.hpp"

#include "native/dshow/dshow_common.hpp"

#include <mfapi.h>
#include <uuids.h>

namespace fpv {

std::uint32_t FourCCFromSubtype(const GUID& subtype) noexcept {
    // MF video subtype GUIDs reuse the classic DirectShow MEDIASUBTYPE values.
    if (IsEqualGUID(subtype, MFVideoFormat_YUY2)) return kFourCC_YUY2;
    if (IsEqualGUID(subtype, MFVideoFormat_UYVY)) return kFourCC_UYVY;
    if (IsEqualGUID(subtype, MFVideoFormat_NV12)) return kFourCC_NV12;
    if (IsEqualGUID(subtype, MFVideoFormat_I420)) return kFourCC_I420;
    if (IsEqualGUID(subtype, MFVideoFormat_YV12)) return kFourCC_YV12;
    if (IsEqualGUID(subtype, MFVideoFormat_RGB24)) return kFourCC_RGB24;
    if (IsEqualGUID(subtype, MFVideoFormat_RGB32)) return kFourCC_RGB32;
    if (IsEqualGUID(subtype, MFVideoFormat_MJPG)) return kFourCC_MJPG;
    return 0;
}

GUID SubtypeFromFourCC(std::uint32_t fourcc) noexcept {
    switch (fourcc) {
        case kFourCC_YUY2: return MFVideoFormat_YUY2;
        case kFourCC_UYVY: return MFVideoFormat_UYVY;
        case kFourCC_NV12: return MFVideoFormat_NV12;
        case kFourCC_I420: return MFVideoFormat_I420;
        case kFourCC_YV12: return MFVideoFormat_YV12;
        case kFourCC_RGB24: return MFVideoFormat_RGB24;
        case kFourCC_RGB32: return MFVideoFormat_RGB32;
        case kFourCC_MJPG: return MFVideoFormat_MJPG;
        default: return GUID_NULL;
    }
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(n > 1 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), n);
    return out;
}

std::string WideToUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 1 ? n - 1 : 0, '\0');
    if (n > 1) {
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, out.data(), n, nullptr, nullptr);
    }
    return out;
}

static std::wstring ReadProperty(IPropertyBag* bag, const wchar_t* key) {
    if (!bag) return {};
    VARIANT var;
    VariantInit(&var);
    std::wstring value;
    if (SUCCEEDED(bag->Read(key, &var, nullptr)) && var.vt == VT_BSTR && var.bstrVal) {
        value = var.bstrVal;
    }
    VariantClear(&var);
    return value;
}

ComPtr<IBaseFilter> FindCaptureFilter(const std::wstring& devicePath,
                                      const std::wstring& friendlyName) {
    ComPtr<ICreateDevEnum> devEnum;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ICreateDevEnum, reinterpret_cast<void**>(devEnum.GetAddressOf()));
    if (FAILED(hr)) return nullptr;

    ComPtr<IEnumMoniker> enumMoniker;
    hr = devEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory,
                                        enumMoniker.GetAddressOf(), 0);
    if (hr != S_OK || !enumMoniker) return nullptr;  // S_FALSE == no devices

    ComPtr<IMoniker> moniker;
    while (enumMoniker->Next(1, moniker.GetAddressOf(), nullptr) == S_OK) {
        ComPtr<IPropertyBag> bag;
        std::wstring path, name;
        if (SUCCEEDED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                             reinterpret_cast<void**>(bag.GetAddressOf())))) {
            path = ReadProperty(bag.Get(), L"DevicePath");
            name = ReadProperty(bag.Get(), L"FriendlyName");
        }
        const bool match = (!devicePath.empty() && path == devicePath) ||
                           (devicePath.empty() && !friendlyName.empty() && name == friendlyName);
        if (match) {
            ComPtr<IBaseFilter> filter;
            if (SUCCEEDED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter,
                                                reinterpret_cast<void**>(filter.GetAddressOf())))) {
                return filter;
            }
        }
        moniker.Reset();
    }
    return nullptr;
}

}  // namespace fpv
