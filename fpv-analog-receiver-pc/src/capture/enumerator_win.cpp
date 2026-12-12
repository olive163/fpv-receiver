// SPDX-License-Identifier: GPL-3.0-or-later
// Device discovery for the Windows build: Media Foundation first (UVC class
// driver), DirectShow second (legacy EasyCap chipsets), then RTL-SDR dongles
// via SetupAPI. Both video APIs are listed on purpose: when one backend cannot
// drive a grabber, the same device can be opened through the other one.
#include "capture/capture_util_win.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"
#include "native/dshow/dshow_common.hpp"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <vector>

namespace fpv {

using Microsoft::WRL::ComPtr;
using dshow::FreeMediaType;

namespace {

std::vector<FrameFormat> ProbeMfFormats(IMFSourceReader* reader) {
    std::vector<FrameFormat> out;
    if (!reader) return out;
    for (DWORD i = 0; i < 64; ++i) {
        ComPtr<IMFMediaType> type;
        if (FAILED(reader->GetNativeMediaType(0, i, type.GetAddressOf())) || !type) break;

        GUID subtype = GUID_NULL;
        type->GetGUID(MF_MT_SUBTYPE, &subtype);
        UINT32 width = 0, height = 0, fpsNum = 0, fpsDen = 1;
        MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &width, &height);
        MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &fpsNum, &fpsDen);

        const std::uint32_t fourcc = FourCCFromSubtype(subtype);
        if (fourcc == 0 || width == 0 || height == 0) continue;
        const FrameFormat f{fourcc, width, height,
                            {static_cast<std::int32_t>(fpsNum), static_cast<std::int32_t>(fpsDen)}};
        out.push_back(f);
    }
    return out;
}

std::vector<SourceDescriptor> EnumerateMfInternal() {
    std::vector<SourceDescriptor> out;
    ComPtr<IMFAttributes> attrs;
    if (FAILED(MFCreateAttributes(attrs.GetAddressOf(), 1))) return out;
    attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                   MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

    IMFActivate** devices = nullptr;
    UINT32 count = 0;
    if (FAILED(MFEnumDeviceSources(attrs.Get(), &devices, &count)) || !devices) return out;

    for (UINT32 i = 0; i < count; ++i) {
        LPWSTR name = nullptr;
        UINT32 len = 0;
        devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &len);
        LPWSTR link = nullptr;
        devices[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK,
                                       &link, &len);

        SourceDescriptor d;
        d.kind = SourceKind::MediaFoundation;
        d.symbolicLink = link ? WideToUtf8(link) : "";
        d.id = "mf:" + d.symbolicLink;
        d.displayName = (name ? WideToUtf8(name) : "Video device") + " (Media Foundation)";
        // MF cannot drive IAMAnalogVideoDecoder: standard switching is a
        // DirectShow feature. Say so instead of silently ignoring it.
        d.supportsStandardSwitch = false;
        d.driverNote = "UVC class driver";

        ComPtr<IMFMediaSource> source;
        ComPtr<IMFSourceReader> reader;
        if (SUCCEEDED(devices[i]->ActivateObject(IID_IMFMediaSource,
                                                 reinterpret_cast<void**>(source.GetAddressOf()))) &&
            SUCCEEDED(MFCreateSourceReaderFromMediaSource(source.Get(), nullptr,
                                                          reader.GetAddressOf()))) {
            d.formats = ProbeMfFormats(reader.Get());
            ComPtr<IMFMediaType> audioType;
            d.hasAudio = SUCCEEDED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM,
                                                              0, audioType.GetAddressOf()));
            if (d.hasAudio) d.driverNote += ", audio pin";
        }
        if (name) CoTaskMemFree(name);
        if (link) CoTaskMemFree(link);
        if (source) devices[i]->ShutdownObject(source.Get());
        devices[i]->Release();
        out.push_back(std::move(d));
    }
    CoTaskMemFree(devices);
    return out;
}

std::vector<FrameFormat> ProbeDshowFormats(IBaseFilter* filter, bool& standardSwitch) {
    std::vector<FrameFormat> out;
    ComPtr<IEnumPins> enumPins;
    if (!filter || FAILED(filter->EnumPins(enumPins.GetAddressOf()))) return out;

    ComPtr<IPin> pin;
    while (enumPins->Next(1, pin.GetAddressOf(), nullptr) == S_OK) {
        ComPtr<IAMStreamConfig> config;
        if (FAILED(pin->QueryInterface(IID_IAMStreamConfig,
                                       reinterpret_cast<void**>(config.GetAddressOf())))) {
            pin.Reset();
            continue;
        }
        int capsCount = 0, capsSize = 0;
        if (FAILED(config->GetNumberOfCapabilities(&capsCount, &capsSize)) ||
            capsSize < static_cast<int>(sizeof(VIDEO_STREAM_CONFIG_CAPS))) {
            pin.Reset();
            continue;
        }
        std::vector<std::uint8_t> capsBuf(static_cast<std::size_t>(capsSize));
        for (int i = 0; i < capsCount && out.size() < 64; ++i) {
            AM_MEDIA_TYPE* mt = nullptr;
            auto* caps = reinterpret_cast<VIDEO_STREAM_CONFIG_CAPS*>(capsBuf.data());
            if (FAILED(config->GetStreamCaps(i, &mt, capsBuf.data())) || !mt) continue;
            if (mt->formattype == FORMAT_VideoInfo && mt->pbFormat) {
                const auto* vih = reinterpret_cast<VIDEOINFOHEADER*>(mt->pbFormat);
                const std::uint32_t fourcc = FourCCFromSubtype(mt->subtype);
                const long height = vih->bmiHeader.biHeight < 0 ? -vih->bmiHeader.biHeight
                                                                : vih->bmiHeader.biHeight;
                const double fps = vih->AvgTimePerFrame > 0
                                       ? 1e7 / static_cast<double>(vih->AvgTimePerFrame)
                                       : 0.0;
                if (fourcc != 0 && vih->bmiHeader.biWidth > 0 && height > 0) {
                    out.push_back({fourcc, static_cast<std::uint32_t>(vih->bmiHeader.biWidth),
                                   static_cast<std::uint32_t>(height),
                                   {static_cast<std::int32_t>(fps * 1000.0 + 0.5), 1000}});
                }
                if (caps->VideoStandard != AnalogVideo_None) standardSwitch = true;
            }
            dshow::DeleteMediaType(mt);
        }
        pin.Reset();
    }
    return out;
}

bool HasAudioPin(IBaseFilter* filter) {
    ComPtr<IEnumPins> enumPins;
    if (!filter || FAILED(filter->EnumPins(enumPins.GetAddressOf()))) return false;
    ComPtr<IPin> pin;
    while (enumPins->Next(1, pin.GetAddressOf(), nullptr) == S_OK) {
        ComPtr<IEnumMediaTypes> enumTypes;
        if (SUCCEEDED(pin->EnumMediaTypes(enumTypes.GetAddressOf())) && enumTypes) {
            AM_MEDIA_TYPE* mt = nullptr;
            ULONG fetched = 0;
            while (enumTypes->Next(1, &mt, &fetched) == S_OK && mt) {
                const bool audio = IsEqualGUID(mt->majortype, MEDIATYPE_Audio);
                dshow::DeleteMediaType(mt);
                if (audio) return true;
            }
        }
        pin.Reset();
    }
    return false;
}

std::vector<SourceDescriptor> EnumerateDshowInternal() {
    std::vector<SourceDescriptor> out;
    ComPtr<ICreateDevEnum> devEnum;
    if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ICreateDevEnum,
                                reinterpret_cast<void**>(devEnum.GetAddressOf())))) {
        return out;
    }
    ComPtr<IEnumMoniker> enumMoniker;
    if (devEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory,
                                       enumMoniker.GetAddressOf(), 0) != S_OK ||
        !enumMoniker) {
        return out;
    }

    ComPtr<IMoniker> moniker;
    while (enumMoniker->Next(1, moniker.GetAddressOf(), nullptr) == S_OK) {
        std::wstring path, name;
        ComPtr<IPropertyBag> bag;
        if (SUCCEEDED(moniker->BindToStorage(nullptr, nullptr, IID_IPropertyBag,
                                             reinterpret_cast<void**>(bag.GetAddressOf())))) {
            VARIANT var;
            VariantInit(&var);
            if (SUCCEEDED(bag->Read(L"DevicePath", &var, nullptr)) && var.vt == VT_BSTR) {
                path = var.bstrVal;
            }
            VariantClear(&var);
            VariantInit(&var);
            if (SUCCEEDED(bag->Read(L"FriendlyName", &var, nullptr)) && var.vt == VT_BSTR) {
                name = var.bstrVal;
            }
            VariantClear(&var);
        }

        SourceDescriptor d;
        d.kind = SourceKind::DirectShow;
        d.symbolicLink = WideToUtf8(path);
        d.id = "dshow:" + (path.empty() ? name : path);
        d.displayName = (name.empty() ? "Video device" : WideToUtf8(name)) + " (DirectShow)";
        d.driverNote = "legacy filter graph";

        ComPtr<IBaseFilter> filter;
        if (SUCCEEDED(moniker->BindToObject(nullptr, nullptr, IID_IBaseFilter,
                                            reinterpret_cast<void**>(filter.GetAddressOf())))) {
            bool standardSwitch = false;
            d.formats = ProbeDshowFormats(filter.Get(), standardSwitch);
            d.supportsStandardSwitch = standardSwitch;
            d.hasAudio = HasAudioPin(filter.Get());
            if (standardSwitch) d.driverNote += ", PAL/NTSC switchable";
            if (d.hasAudio) d.driverNote += ", audio pin";
        }
        moniker.Reset();
        out.push_back(std::move(d));
    }
    return out;
}

}  // namespace

std::vector<SourceDescriptor> EnumerateMfSources() { return EnumerateMfInternal(); }
std::vector<SourceDescriptor> EnumerateDshowSources() { return EnumerateDshowInternal(); }

std::vector<SourceDescriptor> EnumerateWindowsSources() {
    std::vector<SourceDescriptor> all = EnumerateMfInternal();
    const std::size_t mfCount = all.size();
    auto dshowDevices = EnumerateDshowInternal();
    const std::size_t dshowCount = dshowDevices.size();
    all.insert(all.end(), std::make_move_iterator(dshowDevices.begin()),
               std::make_move_iterator(dshowDevices.end()));
    auto sdrDevices = EnumerateRtlSdrDevices();
    const std::size_t sdrCount = sdrDevices.size();
    all.insert(all.end(), std::make_move_iterator(sdrDevices.begin()),
               std::make_move_iterator(sdrDevices.end()));
    FPV_LOGI_C("enum", "MF=%zu DShow=%zu SDR=%zu", mfCount, dshowCount, sdrCount);
    return all;
}

}  // namespace fpv
