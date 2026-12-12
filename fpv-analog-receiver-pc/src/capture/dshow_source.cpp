// SPDX-License-Identifier: GPL-3.0-or-later
// DirectShow capture path: the fallback for EasyCap-era grabbers (STK1160,
// UTV007, EM2860 + SAA7113, HTV600/800, SMI2021) whose vendor filters misbehave
// under Media Foundation. Also the only path that can switch PAL/NTSC/SECAM in
// software, through IAMAnalogVideoDecoder::put_TVFormat.
#include "capture/capture_util_win.hpp"

#include "fpv/core/frame_format.hpp"
#include "fpv/core/log.hpp"
#include "fpv/platform/factories.hpp"
#include "native/dshow/dshow_common.hpp"

#include <amaudio.h>
#include <dshow.h>
#include <uuids.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <vector>

namespace fpv {

using Microsoft::WRL::ComPtr;
using dshow::FreeMediaType;

namespace {

class DshowVideoSource;

/// COM callback object: DShow delivers each captured frame here on its own
/// streaming thread. We copy into the shared FrameQueue immediately.
class GrabberCallback final : public ISampleGrabberCB {
public:
    explicit GrabberCallback(DshowVideoSource* owner) : owner_(owner) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(ISampleGrabberCB)) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++refCount_; }
    STDMETHODIMP_(ULONG) Release() override {
        const ULONG r = --refCount_;
        if (r == 0) delete this;
        return r;
    }
    STDMETHODIMP SampleCB(double, IMediaSample*) override { return E_NOTIMPL; }
    STDMETHODIMP BufferCB(double time, BYTE* buffer, long length) override;

private:
    DshowVideoSource* owner_;
    std::atomic<ULONG> refCount_{1};
};

class DshowVideoSource final : public IVideoSource {
public:
    DshowVideoSource() = default;
    ~DshowVideoSource() override { Stop(); }

    bool Start(const SourceDescriptor& device, const CaptureConfig& config,
               FrameQueue& queue) override {
        Stop();
        device_ = device;
        queue_ = &queue;

        filter_ = FindCaptureFilter(Utf8ToWide(device.symbolicLink), {});
        if (!filter_) {
            status_ = "DirectShow cannot find: " + device.displayName;
            FPV_LOGW_C("dshow", "%s", status_.c_str());
            return false;
        }

        if (!CreateGraph()) return false;

        GUID subtype = MEDIASUBTYPE_YUY2;
        if (config.requested.Valid()) {
            const GUID wanted = SubtypeFromFourCC(config.requested.fourcc);
            if (!IsEqualGUID(wanted, GUID_NULL)) subtype = wanted;
        }
        if (!SelectFormat(config, subtype)) {
            DestroyGraph();
            return false;
        }

        // Try the native subtype first (no colour converter = less latency);
        // fall back to RGB24 which every graph can synthesise.
        if (!BuildPipeline(subtype)) {
            FPV_LOGW_C("dshow", "native subtype refused, retrying with RGB24");
            if (!BuildPipeline(MEDIASUBTYPE_RGB24)) {
                status_ = "RenderStream failed for " + device.displayName;
                DestroyGraph();
                return false;
            }
        }

        if (!ApplyStandard(config.standard) && config.standard != VideoStandard::Auto) {
            // Keep running: many receivers are switched on the hardware side.
            FPV_LOGW_C("dshow", "%s", status_.c_str());
        }

        callback_.Attach(new GrabberCallback(this));
        grabber_->SetCallback(callback_.Get(), 1);  // BufferCB

        const HRESULT hr = control_->Run();
        if (FAILED(hr)) {
            status_ = "IMediaControl::Run failed (0x" + std::to_string(static_cast<long>(hr)) + ")";
            FPV_LOGE_C("dshow", "%s", status_.c_str());
            Stop();
            return false;
        }
        running_.store(true);
        FPV_LOGI_C("dshow", "capture started: %s", format_.ToString().c_str());
        return true;
    }

    void Stop() override {
        running_.store(false);
        if (control_) control_->Stop();
        if (grabber_) grabber_->SetCallback(nullptr, 1);
        callback_.Reset();
        DestroyGraph();
        queue_ = nullptr;
    }

    [[nodiscard]] bool IsRunning() const override { return running_.load(); }

    bool ApplyStandard(VideoStandard standard) override {
        if (standard == VideoStandard::Auto) return true;
        ComPtr<IAMAnalogVideoDecoder> decoder;
        HRESULT hr = builder_->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video,
                                             filter_.Get(), IID_IAMAnalogVideoDecoder,
                                             reinterpret_cast<void**>(decoder.GetAddressOf()));
        if (FAILED(hr) || !decoder) {
            status_ =
                "This grabber does not expose PAL/NTSC control. Change the standard on the "
                "receiver itself, or switch to the Media Foundation entry.";
            return false;
        }
        LONG supported = AnalogVideo_None;
        decoder->get_AvailableTVFormats(&supported);

        AnalogVideoStandard wanted = AnalogVideo_PAL_B;
        if (standard == VideoStandard::NTSC) wanted = AnalogVideo_NTSC_M;
        else if (standard == VideoStandard::SECAM) wanted = AnalogVideo_SECAM_B;

        if ((supported & wanted) == 0) {
            // Fall back to any format of the same family.
            if (standard == VideoStandard::PAL && (supported & AnalogVideo_PAL_B) == 0) {
                wanted = (supported & AnalogVideo_PAL_D)   ? AnalogVideo_PAL_D
                         : (supported & AnalogVideo_PAL_G) ? AnalogVideo_PAL_G
                         : (supported & AnalogVideo_PAL_I) ? AnalogVideo_PAL_I
                                                           : wanted;
            }
        }
        hr = decoder->put_TVFormat(wanted);
        if (FAILED(hr)) {
            status_ = "put_TVFormat rejected the requested standard";
            return false;
        }
        status_ = std::string("video standard set to ") + ToString(standard);
        FPV_LOGI_C("dshow", "%s", status_.c_str());
        return true;
    }

    [[nodiscard]] FrameFormat ActiveFormat() const override { return format_; }
    [[nodiscard]] std::string Status() const override { return status_; }
    [[nodiscard]] float SignalLevel() const override { return signal_.load(); }

    /// Called by GrabberCallback on the streaming thread.
    void OnFrame(double time, BYTE* buffer, long length) {
        if (!queue_ || !buffer || length <= 0 || !running_.load()) return;

        Frame frame;
        frame.format = format_;
        frame.stride = stride_;
        frame.sequence = sequence_++;
        frame.timestampUs = static_cast<std::int64_t>(time * 1e6);

        const PixelFormat pf = PixelFormatFromFourCC(format_.fourcc);
        const std::size_t lumaBytes = static_cast<std::size_t>(stride_) * format_.height;
        const std::size_t expected = IsPlanar(pf) ? lumaBytes + lumaBytes / 2 : lumaBytes;
        if (static_cast<std::size_t>(length) < lumaBytes) return;

        frame.data.resize(expected);
        if (IsPlanar(pf)) {
            std::memcpy(frame.data.data(), buffer, std::min<std::size_t>(expected, length));
        } else {
            for (std::uint32_t y = 0; y < format_.height; ++y) {
                const std::uint32_t srcRow = bottomUp_ ? (format_.height - 1 - y) : y;
                std::memcpy(frame.data.data() + static_cast<std::size_t>(y) * stride_,
                            buffer + static_cast<std::size_t>(srcRow) * stride_, stride_);
            }
        }
        queue_->Push(std::move(frame));

        ++healthFrames_;
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - healthStart_).count();
        if (elapsed >= 1.0) {
            const double nominal = std::max(1.0, format_.fps.ToDouble());
            signal_.store(
                static_cast<float>(std::clamp((healthFrames_ / elapsed) / nominal, 0.0, 1.0)));
            healthFrames_ = 0;
            healthStart_ = now;
        }
    }

private:
    bool CreateGraph() {
        HRESULT hr = CoCreateInstance(CLSID_FilterGraph, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_IGraphBuilder,
                                      reinterpret_cast<void**>(graph_.GetAddressOf()));
        if (FAILED(hr)) return false;
        hr = CoCreateInstance(CLSID_CaptureGraphBuilder2, nullptr, CLSCTX_INPROC_SERVER,
                              IID_ICaptureGraphBuilder2,
                              reinterpret_cast<void**>(builder_.GetAddressOf()));
        if (FAILED(hr)) return false;
        builder_->SetFiltergraph(graph_.Get());
        graph_->AddFilter(filter_.Get(), L"FPV Capture Source");
        return true;
    }

    void DestroyGraph() {
        if (graph_) {
            graph_->RemoveFilter(filter_.Get());
        }
        control_.Reset();
        grabber_.Reset();
        grabberFilter_.Reset();
        nullRenderer_.Reset();
        builder_.Reset();
        graph_.Reset();
    }

    bool SelectFormat(const CaptureConfig& config, GUID& subtype) {
        ComPtr<IAMStreamConfig> streamConfig;
        HRESULT hr = builder_->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video,
                                             filter_.Get(), IID_IAMStreamConfig,
                                             reinterpret_cast<void**>(streamConfig.GetAddressOf()));
        if (FAILED(hr) || !streamConfig) {
            // No stream config: whatever the graph produces is what we get.
            status_ = "IAMStreamConfig unavailable, using driver defaults";
            return true;
        }

        int capsCount = 0, capsSize = 0;
        if (FAILED(streamConfig->GetNumberOfCapabilities(&capsCount, &capsSize)) ||
            capsSize < static_cast<int>(sizeof(VIDEO_STREAM_CONFIG_CAPS))) {
            return true;
        }

        std::vector<std::uint8_t> capsBuf(static_cast<std::size_t>(capsSize));
        std::vector<FrameFormat> formats;
        std::vector<AM_MEDIA_TYPE*> mediaTypes(static_cast<std::size_t>(capsCount), nullptr);
        LONG standards = AnalogVideo_None;

        for (int i = 0; i < capsCount; ++i) {
            AM_MEDIA_TYPE* mt = nullptr;
            auto* caps = reinterpret_cast<VIDEO_STREAM_CONFIG_CAPS*>(capsBuf.data());
            if (FAILED(streamConfig->GetStreamCaps(i, &mt, capsBuf.data())) || !mt) continue;
            mediaTypes[static_cast<std::size_t>(i)] = mt;
            if (mt->formattype == FORMAT_VideoInfo && mt->pbFormat) {
                const auto* vih = reinterpret_cast<VIDEOINFOHEADER*>(mt->pbFormat);
                const long height = vih->bmiHeader.biHeight < 0 ? -vih->bmiHeader.biHeight
                                                                : vih->bmiHeader.biHeight;
                const double fps = vih->AvgTimePerFrame > 0
                                       ? 1e7 / static_cast<double>(vih->AvgTimePerFrame)
                                       : 0.0;
                const std::uint32_t fourcc = FourCCFromSubtype(mt->subtype);
                if (fourcc != 0 && vih->bmiHeader.biWidth > 0 && height > 0) {
                    formats.push_back({fourcc, static_cast<std::uint32_t>(vih->bmiHeader.biWidth),
                                       static_cast<std::uint32_t>(height),
                                       {static_cast<std::int32_t>(fps * 1000.0 + 0.5), 1000}});
                }
                standards |= caps->VideoStandard;
            }
        }

        int best = -1;
        if (config.requested.Valid()) {
            best = SelectBestFormat(formats, config.requested.width, config.requested.height,
                                    config.requested.fps.ToDouble());
        } else {
            best = SelectBestFormat(formats, 0, 0, 0.0);
        }

        bool ok = true;
        if (best >= 0) {
            AM_MEDIA_TYPE* chosen = mediaTypes[static_cast<std::size_t>(best)];
            if (chosen) {
                hr = streamConfig->SetFormat(chosen);
                if (FAILED(hr)) {
                    status_ = "IAMStreamConfig::SetFormat refused " + formats[best].ToString();
                    FPV_LOGW_C("dshow", "%s", status_.c_str());
                    ok = false;
                } else {
                    subtype = chosen->subtype;
                }
            }
        }
        for (AM_MEDIA_TYPE* mt : mediaTypes) dshow::DeleteMediaType(mt);
        supportsStandardSwitch_ = standards != AnalogVideo_None;
        return ok;
    }

    bool BuildPipeline(const GUID& subtype) {
        HRESULT hr = CoCreateInstance(dshow::kCLSID_SampleGrabber, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_IBaseFilter,
                                      reinterpret_cast<void**>(grabberFilter_.GetAddressOf()));
        if (FAILED(hr)) return false;
        hr = grabberFilter_->QueryInterface(__uuidof(ISampleGrabber),
                                            reinterpret_cast<void**>(grabber_.GetAddressOf()));
        if (FAILED(hr)) return false;

        AM_MEDIA_TYPE mt{};
        mt.majortype = MEDIATYPE_Video;
        mt.subtype = subtype;
        grabber_->SetMediaType(&mt);
        grabber_->SetOneShot(FALSE);
        grabber_->SetBufferSamples(TRUE);

        hr = CoCreateInstance(dshow::kCLSID_NullRenderer, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IBaseFilter,
                              reinterpret_cast<void**>(nullRenderer_.GetAddressOf()));
        if (FAILED(hr)) return false;

        graph_->AddFilter(grabberFilter_.Get(), L"Sample Grabber");
        graph_->AddFilter(nullRenderer_.Get(), L"Null Renderer");

        hr = builder_->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, filter_.Get(),
                                    grabberFilter_.Get(), nullRenderer_.Get());
        if (FAILED(hr)) {
            graph_->RemoveFilter(grabberFilter_.Get());
            graph_->RemoveFilter(nullRenderer_.Get());
            grabber_.Reset();
            grabberFilter_.Reset();
            nullRenderer_.Reset();
            return false;
        }

        AM_MEDIA_TYPE connected{};
        if (FAILED(grabber_->GetConnectedMediaType(&connected)) || !connected.pbFormat) {
            return false;
        }
        const auto* vih = reinterpret_cast<VIDEOINFOHEADER*>(connected.pbFormat);
        const long height = vih->bmiHeader.biHeight < 0 ? -vih->bmiHeader.biHeight
                                                        : vih->bmiHeader.biHeight;
        const double fps = vih->AvgTimePerFrame > 0 ? 1e7 / static_cast<double>(vih->AvgTimePerFrame)
                                                    : 0.0;
        format_ = {FourCCFromSubtype(connected.subtype),
                   static_cast<std::uint32_t>(vih->bmiHeader.biWidth),
                   static_cast<std::uint32_t>(height),
                   {static_cast<std::int32_t>(fps * 1000.0 + 0.5), 1000}};

        stride_ = DefaultStride(format_);
        if (vih->bmiHeader.biSizeImage > 0 && height > 0) {
            const std::uint32_t fromImage =
                vih->bmiHeader.biSizeImage / static_cast<std::uint32_t>(height);
            if (fromImage > stride_) stride_ = fromImage;  // padded rows
        }
        const PixelFormat pf = PixelFormatFromFourCC(format_.fourcc);
        bottomUp_ = vih->bmiHeader.biHeight > 0 && !IsPlanar(pf);
        FreeMediaType(connected);

        hr = graph_->QueryInterface(IID_IMediaControl,
                                    reinterpret_cast<void**>(control_.GetAddressOf()));
        return SUCCEEDED(hr);
    }

    SourceDescriptor device_;
    ComPtr<IBaseFilter> filter_;
    ComPtr<IGraphBuilder> graph_;
    ComPtr<ICaptureGraphBuilder2> builder_;
    ComPtr<IBaseFilter> grabberFilter_;
    ComPtr<ISampleGrabber> grabber_;
    ComPtr<IBaseFilter> nullRenderer_;
    ComPtr<IMediaControl> control_;
    ComPtr<ISampleGrabberCB> callback_;
    FrameFormat format_;
    std::uint32_t stride_ = 0;
    bool bottomUp_ = false;
    bool supportsStandardSwitch_ = false;
    FrameQueue* queue_ = nullptr;
    std::string status_;
    std::atomic<bool> running_{false};
    std::atomic<float> signal_{-1.0f};
    std::uint64_t sequence_ = 0;
    std::uint64_t healthFrames_ = 0;
    std::chrono::steady_clock::time_point healthStart_ = std::chrono::steady_clock::now();
};

STDMETHODIMP GrabberCallback::BufferCB(double time, BYTE* buffer, long length) {
    if (owner_) owner_->OnFrame(time, buffer, length);
    return S_OK;
}

}  // namespace

VideoSourcePtr CreateDshowVideoSource() { return std::make_unique<DshowVideoSource>(); }

}  // namespace fpv
