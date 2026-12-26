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
// Work graphs. Functions that return a structure take a pointer to it instead, which is what the compiler makes of them anyway.
struct ProgramId { UINT64 data[4]; };
struct GraphDesc { LPCWSTR name; UINT flags, entries; const void* entry; UINT nodes; const void* node; };                          // D3D12_WORK_GRAPH_DESC; flag 1: all nodes of the library
struct GraphMemory { UINT64 min, max; UINT step; };                                                                                 // D3D12_WORK_GRAPH_MEMORY_REQUIREMENTS
struct SetProgramDesc { UINT type = 5; struct { ProgramId id{}; UINT flags = 1; D3D12_GPU_VIRTUAL_ADDRESS_RANGE memory{}; D3D12_GPU_VIRTUAL_ADDRESS_RANGE_AND_STRIDE local{}; } graph; };   // type 5: work graph; flag 1: initialize the memory
struct DispatchGraphDesc { UINT mode = 0; struct { UINT entry = 0, count = 0; const void* records = nullptr; UINT64 stride = 0; } input; UINT64 unused[8]{}; };                             // mode 0: records from the CPU
const auto kExecutable = (D3D12_STATE_OBJECT_TYPE)4; constexpr auto kWorkGraph = (D3D12_STATE_SUBOBJECT_TYPE)13;
struct List10 : List9 {                                          // ID3D12GraphicsCommandList10
    static constexpr GUID iid{0x7013c015, 0xd161, 0x4b63, {0xa0, 0x8c, 0x23, 0x85, 0x52, 0xdd, 0x8a, 0xcc}};
    virtual void STDMETHODCALLTYPE SetProgram(const SetProgramDesc*) = 0;
    virtual void STDMETHODCALLTYPE DispatchGraph(const DispatchGraphDesc*) = 0;
};
struct ProgramIds : ID3D12StateObjectProperties {                // ID3D12StateObjectProperties1
    static constexpr GUID iid{0x460caac7, 0x1d24, 0x446a, {0xa1, 0x84, 0xca, 0x67, 0xdb, 0x49, 0x41, 0x38}};
    virtual ProgramId* STDMETHODCALLTYPE GetProgramIdentifier(ProgramId*, LPCWSTR name) = 0;
};
struct GraphInfo : IUnknown {                                    // ID3D12WorkGraphProperties, up to the last function needed
    static constexpr GUID iid{0x065acf71, 0xf863, 0x4b89, {0x82, 0xf4, 0x02, 0xe4, 0xd5, 0x88, 0x67, 0x57}};
    virtual UINT STDMETHODCALLTYPE GetNumWorkGraphs() = 0; virtual LPCWSTR STDMETHODCALLTYPE GetProgramName(UINT) = 0; virtual UINT STDMETHODCALLTYPE GetWorkGraphIndex(LPCWSTR) = 0; virtual UINT STDMETHODCALLTYPE GetNumNodes(UINT) = 0;
    struct NodeId { LPCWSTR name; UINT index; }; virtual NodeId* STDMETHODCALLTYPE GetNodeID(NodeId*, UINT, UINT) = 0; virtual UINT STDMETHODCALLTYPE GetNodeIndex(UINT, NodeId) = 0; virtual UINT STDMETHODCALLTYPE GetNodeLocalRootArgumentsTableIndex(UINT, UINT) = 0;
    virtual UINT STDMETHODCALLTYPE GetNumEntrypoints(UINT) = 0; virtual NodeId* STDMETHODCALLTYPE GetEntrypointID(NodeId*, UINT, UINT) = 0; virtual UINT STDMETHODCALLTYPE GetEntrypointIndex(UINT, NodeId) = 0; virtual UINT STDMETHODCALLTYPE GetEntrypointRecordSizeInBytes(UINT, UINT) = 0;
    virtual void STDMETHODCALLTYPE GetWorkGraphMemoryRequirements(UINT, GraphMemory*) = 0;
};
template <class T> ComPtr<T> newer(IUnknown* o) { ComPtr<T> l; HR12(o->QueryInterface(T::iid, (void**)l.GetAddressOf())); return l; }
template <class T> ComPtr<T> newer(Cmd& c) { ComPtr<T> l; HR12(c->QueryInterface(T::iid, (void**)l.GetAddressOf())); return l; }
}
