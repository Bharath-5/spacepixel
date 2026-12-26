// The newest parts of d3d12.h that tests use. Declared here, because the header of the installed Windows SDK or MinGW may be older.
#pragma once
#include "backend/d3d12/dx12.h"
#ifndef __ID3D12Device10_INTERFACE_DEFINED__
#error "The Windows SDK is too old: enhanced barriers need version 10.0.22621 or newer. Install it with the Visual Studio Installer."
#endif
namespace d12 {
const auto kGpuUpload = (D3D12_HEAP_TYPE)5; const auto kMinMipFeedback = (DXGI_FORMAT)189;   // const, not constexpr: outside the range of the older enums
const auto kDynamicDepthBias = (D3D12_PIPELINE_STATE_FLAGS)4, kDynamicStripCut = (D3D12_PIPELINE_STATE_FLAGS)8;
struct List8 : ID3D12GraphicsCommandList7 {                      // ID3D12GraphicsCommandList8
    static constexpr GUID iid{0xee936ef9, 0x599d, 0x4d28, {0x93, 0x8e, 0x23, 0xc4, 0xad, 0x05, 0xce, 0x51}};
    virtual void STDMETHODCALLTYPE OMSetFrontAndBackStencilRef(UINT front, UINT back) = 0;
};
struct List9 : List8 {                                           // ID3D12GraphicsCommandList9
    static constexpr GUID iid{0x34ed2808, 0xffe6, 0x4c2b, {0xb1, 0x1a, 0xca, 0xbd, 0x2b, 0x0c, 0x59, 0xe1}};
    virtual void STDMETHODCALLTYPE RSSetDepthBias(FLOAT bias, FLOAT clamp, FLOAT slope) = 0;
    virtual void STDMETHODCALLTYPE IASetIndexBufferStripCutValue(D3D12_INDEX_BUFFER_STRIP_CUT_VALUE) = 0;
};
template <class T> ComPtr<T> newer(Cmd& c) { ComPtr<T> l; HR12(c->QueryInterface(T::iid, (void**)l.GetAddressOf())); return l; }
}
