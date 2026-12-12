// SPDX-License-Identifier: GPL-3.0-or-later
// MJPEG decoding through Windows Imaging Component. WIC ships with every
// Windows 10/11 install, so MJPEG grabbers need no third-party JPEG library.
#include "fpv/video/decoder.hpp"

#include "fpv/core/log.hpp"

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace fpv {

using Microsoft::WRL::ComPtr;

JpegDecoder MakePlatformJpegDecoder() {
    ComPtr<IWICImagingFactory> factory;
    const HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_IWICImagingFactory,
                                        reinterpret_cast<void**>(factory.GetAddressOf()));
    if (FAILED(hr)) {
        FPV_LOGE_C("wic", "CLSID_WICImagingFactory unavailable (0x%08lX)",
                   static_cast<unsigned long>(hr));
        return {};
    }

    return [factory](const std::uint8_t* jpeg, std::size_t size, std::vector<std::uint8_t>& out,
                     std::uint32_t& outWidth, std::uint32_t& outHeight) -> bool {
        if (!jpeg || size == 0 || size > 0x7FFFFFFF) return false;

        ComPtr<IWICStream> stream;
        if (FAILED(factory->CreateStream(stream.GetAddressOf()))) return false;
        if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(jpeg),
                                                static_cast<DWORD>(size)))) {
            return false;
        }
        ComPtr<IWICBitmapDecoder> decoder;
        if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr,
                                                    WICDecodeMetadataCacheOnDemand,
                                                    decoder.GetAddressOf()))) {
            return false;
        }
        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return false;

        UINT width = 0, height = 0;
        frame->GetSize(&width, &height);
        if (width == 0 || height == 0) return false;

        ComPtr<IWICFormatConverter> converter;
        if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))) return false;
        if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                                         WICBitmapDitherTypeNone, nullptr, 0.0,
                                         WICBitmapPaletteTypeCustom))) {
            return false;
        }

        out.resize(static_cast<std::size_t>(width) * height * 4);
        if (FAILED(converter->CopyPixels(nullptr, width * 4,
                                         static_cast<UINT>(out.size()), out.data()))) {
            return false;
        }
        outWidth = width;
        outHeight = height;
        return true;
    };
}

}  // namespace fpv
