// SPDX-License-Identifier: GPL-3.0-or-later
// Legacy DirectShow shims. The ISampleGrabber interfaces disappeared from the
// Windows SDK after qedit.h was retired; the declarations below are the
// long-standing public definitions, kept here so EasyCap-era devices (STK1160,
// UTV007, EM2860/SAA7113...) can still be opened through a filter graph.
//
// CLSIDs are private constants so they never collide with strmiids.lib.
#pragma once
#ifdef _WIN32

#include <dshow.h>
#include <wrl/client.h>

#include <cstdint>

namespace fpv::dshow {

using Microsoft::WRL::ComPtr;

// {6B652FFF-11FE-4FCE-92AD-0266B5D7C78F}
MIDL_INTERFACE("6B652FFF-11FE-4FCE-92AD-0266B5D7C78F")
ISampleGrabberCB : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SampleCB(double SampleTime, IMediaSample* pSample) = 0;
    virtual HRESULT STDMETHODCALLTYPE BufferCB(double SampleTime, BYTE* pBuffer,
                                               long BufferLen) = 0;
};

// {89C31040-846B-11CE-97D3-00AA0055595A}
MIDL_INTERFACE("89C31040-846B-11CE-97D3-00AA0055595A")
ISampleGrabber : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetOneShot(BOOL OneShot) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMediaType(const AM_MEDIA_TYPE* pType) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetConnectedMediaType(AM_MEDIA_TYPE* pType) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBufferSamples(BOOL BufferThem) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentBuffer(long* pBufferSize, long* pBuffer) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSample(IMediaSample** ppSample) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCallback(ISampleGrabberCB* pCallback,
                                                  long WhichMethodToCallback) = 0;
};

constexpr GUID kCLSID_SampleGrabber = {
    0xC1F400A0, 0x3F08, 0x11D3, {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}};
constexpr GUID kCLSID_NullRenderer = {
    0xC1F400A4, 0x3F08, 0x11D3, {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}};

/// Free the variable-length pbFormat block of an AM_MEDIA_TYPE.
inline void FreeMediaType(AM_MEDIA_TYPE& mt) {
    if (mt.cbFormat != 0) {
        CoTaskMemFree(mt.pbFormat);
        mt.cbFormat = 0;
        mt.pbFormat = nullptr;
    }
    if (mt.pUnk) {
        mt.pUnk->Release();
        mt.pUnk = nullptr;
    }
}

inline void DeleteMediaType(AM_MEDIA_TYPE* mt) {
    if (!mt) return;
    FreeMediaType(*mt);
    CoTaskMemFree(mt);
}

}  // namespace fpv::dshow

#endif  // _WIN32
