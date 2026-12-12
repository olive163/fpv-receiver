// SPDX-License-Identifier: GPL-3.0-or-later
// Media Foundation capture path (the primary one): works with every UVC-class
// grabber through the inbox Windows driver, no vendor driver installation.
#include "capture/capture_util_win.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

namespace fpv {

using Microsoft::WRL::ComPtr;

namespace {

struct NativeType {
    FrameFormat format;
    ComPtr<IMFMediaType> type;
};

class MfVideoSource final : public IVideoSource {
public:
    MfVideoSource() = default;
    ~MfVideoSource() override { Stop(); }

    bool Start(const SourceDescriptor& device, const CaptureConfig& config,
               FrameQueue& queue) override {
        Stop();
        device_ = device;
        queue_ = &queue;
        config_ = config;

        if (!OpenReader(device)) return false;
        if (!SelectFormat(config)) {
            Shutdown();
            return false;
        }

        stop_.store(false);
        running_.store(true);
        thread_ = std::thread([this] { Run(); });
        FPV_LOGI_C("mf", "capture started: %s", format_.ToString().c_str());
        return true;
    }

    void Stop() override {
        stop_.store(true);
        if (thread_.joinable()) thread_.join();
        Shutdown();
        running_.store(false);
    }

    [[nodiscard]] bool IsRunning() const override { return running_.load(); }

    bool ApplyStandard(VideoStandard) override {
        status_ =
            "Media Foundation cannot switch PAL/NTSC/SECAM: use the DirectShow entry "
            "for this device, or change the standard on the receiver itself.";
        FPV_LOGW_C("mf", "%s", status_.c_str());
        return false;
    }

    [[nodiscard]] FrameFormat ActiveFormat() const override { return format_; }
    [[nodiscard]] std::string Status() const override { return status_; }
    [[nodiscard]] float SignalLevel() const override { return signal_.load(); }

private:
    bool OpenReader(const SourceDescriptor& device) {
        ComPtr<IMFAttributes> attrs;
        if (FAILED(MFCreateAttributes(attrs.GetAddressOf(), 1))) return false;
        attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                       MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);

        IMFActivate** devices = nullptr;
        UINT32 count = 0;
        if (FAILED(MFEnumDeviceSources(attrs.Get(), &devices, &count)) || !devices) {
            status_ = "MFEnumDeviceSources failed";
            return false;
        }
        const std::wstring wanted = Utf8ToWide(device.symbolicLink);
        IMFActivate* chosen = nullptr;
        for (UINT32 i = 0; i < count; ++i) {
            if (chosen) {
                devices[i]->Release();
                continue;
            }
            LPWSTR link = nullptr;
            UINT32 len = 0;
            devices[i]->GetAllocatedString(
                MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, &link, &len);
            const bool match = link && wanted == link;
            if (link) CoTaskMemFree(link);
            if (match) chosen = devices[i];
            else devices[i]->Release();
        }
        CoTaskMemFree(devices);
        if (!chosen) {
            status_ = "device is gone: " + device.displayName;
            FPV_LOGW_C("mf", "%s", status_.c_str());
            return false;
        }
        activate_.Attach(chosen);

        if (FAILED(activate_->ActivateObject(IID_IMFMediaSource,
                                             reinterpret_cast<void**>(source_.GetAddressOf())))) {
            status_ = "ActivateObject failed";
            return false;
        }

        // Keep everything in system memory (no DXVA surfaces) and allow the
        // decoder/converter MFTs to translate YUY2/MJPEG for us when asked.
        ComPtr<IMFAttributes> readerAttrs;
        MFCreateAttributes(readerAttrs.GetAddressOf(), 3);
        readerAttrs->SetUINT32(MF_READWRITE_DISABLE_CONVERTERS, FALSE);
        readerAttrs->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
        readerAttrs->SetUINT32(MF_SOURCE_READER_DISABLE_DXVA, TRUE);

        if (FAILED(MFCreateSourceReaderFromMediaSource(source_.Get(), readerAttrs.Get(),
                                                       reader_.GetAddressOf()))) {
            status_ = "MFCreateSourceReaderFromMediaSource failed";
            return false;
        }
        return true;
    }

    bool SelectFormat(const CaptureConfig& config) {
        std::vector<NativeType> natives;
        for (DWORD i = 0; i < 64; ++i) {
            NativeType n;
            if (FAILED(reader_->GetNativeMediaType(0, i, n.type.GetAddressOf())) || !n.type) {
                break;
            }
            GUID subtype = GUID_NULL;
            n.type->GetGUID(MF_MT_SUBTYPE, &subtype);
            UINT32 width = 0, height = 0, fpsNum = 0, fpsDen = 1;
            MFGetAttributeSize(n.type.Get(), MF_MT_FRAME_SIZE, &width, &height);
            MFGetAttributeRatio(n.type.Get(), MF_MT_FRAME_RATE, &fpsNum, &fpsDen);
            const std::uint32_t fourcc = FourCCFromSubtype(subtype);
            if (fourcc == 0 || width == 0 || height == 0) continue;
            n.format = {fourcc, width, height,
                        {static_cast<std::int32_t>(fpsNum), static_cast<std::int32_t>(fpsDen)}};
            natives.push_back(std::move(n));
        }
        if (natives.empty()) {
            status_ = "no usable media types";
            return false;
        }

        std::vector<FrameFormat> formats;
        for (const auto& n : natives) formats.push_back(n.format);

        int best = -1;
        if (config.requested.Valid()) {
            for (std::size_t i = 0; i < natives.size(); ++i) {
                const auto& f = natives[i].format;
                if (f.fourcc == config.requested.fourcc && f.width == config.requested.width &&
                    f.height == config.requested.height) {
                    best = static_cast<int>(i);
                    break;
                }
            }
            if (best < 0) {
                best = SelectBestFormat(formats, config.requested.width, config.requested.height,
                                        config.requested.fps.ToDouble());
            }
        }
        if (best < 0) best = SelectBestFormat(formats, 0, 0, 0.0);
        if (best < 0) {
            status_ = "format selection failed";
            return false;
        }

        const NativeType& chosen = natives[static_cast<std::size_t>(best)];
        if (FAILED(reader_->SetCurrentMediaType(0, nullptr, chosen.type.Get()))) {
            // Let MF convert to RGB32 as a last resort (adds a colour converter).
            ComPtr<IMFMediaType> rgb;
            MFCreateMediaType(rgb.GetAddressOf());
            rgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            rgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
            MFSetAttributeSize(rgb.Get(), MF_MT_FRAME_SIZE, chosen.format.width,
                               chosen.format.height);
            if (FAILED(reader_->SetCurrentMediaType(0, nullptr, rgb.Get()))) {
                status_ = "SetCurrentMediaType failed (" + chosen.format.ToString() + ")";
                return false;
            }
            FPV_LOGW_C("mf", "native format rejected, using MF RGB32 conversion");
        }

        ComPtr<IMFMediaType> current;
        if (FAILED(reader_->GetCurrentMediaType(0, current.GetAddressOf())) || !current) {
            status_ = "GetCurrentMediaType failed";
            return false;
        }
        GUID subtype = GUID_NULL;
        current->GetGUID(MF_MT_SUBTYPE, &subtype);
        UINT32 width = 0, height = 0, fpsNum = 0, fpsDen = 1;
        MFGetAttributeSize(current.Get(), MF_MT_FRAME_SIZE, &width, &height);
        MFGetAttributeRatio(current.Get(), MF_MT_FRAME_RATE, &fpsNum, &fpsDen);
        format_ = {FourCCFromSubtype(subtype), width, height,
                   {static_cast<std::int32_t>(fpsNum), static_cast<std::int32_t>(fpsDen)}};

        const auto rawStride = static_cast<std::int32_t>(
            MFGetAttributeUINT32(current.Get(), MF_MT_DEFAULT_STRIDE, 0));
        bottomUp_ = rawStride < 0;
        stride_ = static_cast<std::uint32_t>(std::abs(rawStride));
        if (stride_ == 0) stride_ = DefaultStride(format_);
        status_ = "Media Foundation: " + format_.ToString();
        return true;
    }

    void Shutdown() {
        queue_ = nullptr;
        reader_.Reset();
        if (activate_ && source_) activate_->ShutdownObject(source_.Get());
        source_.Reset();
        activate_.Reset();
    }

    void Run() {
        auto healthStart = std::chrono::steady_clock::now();
        std::uint64_t healthFrames = 0;
        std::uint64_t sequence = 0;

        while (!stop_.load()) {
            DWORD streamIndex = 0, flags = 0;
            LONGLONG timestamp = 0;
            ComPtr<IMFSample> sample;
            const HRESULT hr = reader_->ReadSample(
                MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &streamIndex, &flags, &timestamp,
                sample.GetAddressOf());
            if (FAILED(hr)) {
                status_ = "ReadSample failed (0x" + std::to_string(static_cast<long>(hr)) + ")";
                FPV_LOGE_C("mf", "%s", status_.c_str());
                break;
            }
            if ((flags & MF_SOURCE_READERF_ERROR) != 0) {
                status_ = "capture stream error (USB bandwidth?)";
                FPV_LOGE_C("mf", "%s", status_.c_str());
                break;
            }
            if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
                status_ = "end of stream";
                break;
            }
            if ((flags & MF_SOURCE_READERF_STREAMTICK) != 0 || !sample) continue;

            ComPtr<IMFMediaBuffer> buffer;
            if (FAILED(sample->ConvertToContiguousBuffer(buffer.GetAddressOf())) || !buffer) {
                continue;
            }
            BYTE* data = nullptr;
            DWORD maxLength = 0, currentLength = 0;
            if (FAILED(buffer->Lock(&data, &maxLength, &currentLength)) || !data) continue;

            Frame frame;
            frame.format = format_;
            frame.sequence = sequence++;
            LONGLONG sampleTime = 0;
            sample->GetSampleTime(&sampleTime);
            frame.timestampUs = sampleTime / 10;  // 100 ns -> us

            const PixelFormat pf = PixelFormatFromFourCC(format_.fourcc);
            if (pf == PixelFormat::MJPEG) {
                frame.stride = 0;
                frame.data.assign(data, data + currentLength);
            } else {
                const std::uint32_t pitch = stride_;
                const std::size_t lumaBytes =
                    static_cast<std::size_t>(pitch) * format_.height;
                const std::size_t total = IsPlanar(pf) ? lumaBytes + lumaBytes / 2 : lumaBytes;
                if (currentLength < lumaBytes) {
                    buffer->Unlock();
                    continue;  // undersized buffer: drop instead of reading OOB
                }
                frame.stride = pitch;
                frame.data.resize(total);
                if (IsPlanar(pf)) {
                    std::memcpy(frame.data.data(), data,
                                std::min<std::size_t>(total, currentLength));
                } else {
                    for (std::uint32_t y = 0; y < format_.height; ++y) {
                        const std::uint32_t srcRow = bottomUp_ ? (format_.height - 1 - y) : y;
                        std::memcpy(frame.data.data() + static_cast<std::size_t>(y) * pitch,
                                    data + static_cast<std::size_t>(srcRow) * pitch, pitch);
                    }
                }
            }
            buffer->Unlock();
            if (queue_) queue_->Push(std::move(frame));

            ++healthFrames;
            const auto now = std::chrono::steady_clock::now();
            const double elapsed = std::chrono::duration<double>(now - healthStart).count();
            if (elapsed >= 1.0) {
                const double measured = static_cast<double>(healthFrames) / elapsed;
                const double nominal = std::max(1.0, format_.fps.ToDouble());
                signal_.store(static_cast<float>(
                    std::clamp(measured / nominal, 0.0, 1.0)));
                healthFrames = 0;
                healthStart = now;
            }
        }
        running_.store(false);
    }

    SourceDescriptor device_;
    CaptureConfig config_{};
    ComPtr<IMFActivate> activate_;
    ComPtr<IMFMediaSource> source_;
    ComPtr<IMFSourceReader> reader_;
    FrameFormat format_;
    std::uint32_t stride_ = 0;
    bool bottomUp_ = false;
    FrameQueue* queue_ = nullptr;
    std::string status_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
    std::atomic<float> signal_{-1.0f};
};

}  // namespace

VideoSourcePtr CreateMfVideoSource() { return std::make_unique<MfVideoSource>(); }

}  // namespace fpv
