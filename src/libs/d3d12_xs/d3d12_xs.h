#pragma once

#include <windows.h>
#include <d3d12.h>
#include <dxgi.h>

// Opaque Xbox types (enough for the public surface we expose)
typedef struct D3D12XBOX_CREATE_DEVICE_PARAMETERS {
    UINT    Version;
    UINT    ProcessDebugFlags;
    UINT    GraphicsCommandQueueRingSizeBytes;
    UINT64  pOffchipTessellationBuffer;          // D3D12_GPU_VIRTUAL_ADDRESS
    UINT    GraphicsScratchMemorySizeBytes;
    UINT    ComputeScratchMemorySizeBytes;
    // Additional Scarlett fields exist; we ignore them for the basic shim
} D3D12XBOX_CREATE_DEVICE_PARAMETERS;

// Process-debug flags (subset)
enum {
    D3D12XBOX_PROCESS_DEBUG_FLAG_NONE                 = 0,
    D3D12XBOX_PROCESS_DEBUG_FLAG_DEBUG_LAYER_ENABLED  = 0x1,
    D3D12XBOX_PROCESS_DEBUG_FLAG_INSTRUMENTED         = 0x2,
};

#ifdef D3D12_XS_EXPORTS
#define D3D12_XS_API __declspec(dllexport)
#else
#define D3D12_XS_API __declspec(dllimport)
#endif

extern "C" {

// ------------------------------------------------------------------
// Standard D3D12 exports (direct forward)
// ------------------------------------------------------------------
D3D12_XS_API HRESULT WINAPI D3D10CreateBlob(SIZE_T NumBytes, LPD3D10BLOB* ppBuffer);

D3D12_XS_API HRESULT WINAPI D3D12CreateDevice(
    _In_opt_ IUnknown* pAdapter,
    D3D_FEATURE_LEVEL MinimumFeatureLevel,
    _In_ REFIID riid,
    _COM_Outptr_opt_ void** ppDevice);

D3D12_XS_API HRESULT WINAPI D3D12CreateRootSignatureDeserializer(
    _In_reads_bytes_(SrcDataSizeInBytes) LPCVOID pSrcData,
    SIZE_T SrcDataSizeInBytes,
    _In_ REFIID pRootSignatureDeserializerInterface,
    _Out_ void** ppRootSignatureDeserializer);

D3D12_XS_API HRESULT WINAPI D3D12CreateVersionedRootSignatureDeserializer(
    _In_reads_bytes_(SrcDataSizeInBytes) LPCVOID pSrcData,
    SIZE_T SrcDataSizeInBytes,
    _In_ REFIID pRootSignatureDeserializerInterface,
    _Out_ void** ppRootSignatureDeserializer);

D3D12_XS_API HRESULT WINAPI D3D12EnableExperimentalFeatures(
    UINT NumFeatures,
    _In_count_(NumFeatures) const IID* pIIDs,
    _In_opt_count_(NumFeatures) void* pConfigurationStructs,
    _In_opt_count_(NumFeatures) UINT* pConfigurationStructSizes);

D3D12_XS_API HRESULT WINAPI D3D12GetDebugInterface(_In_ REFIID riid, _COM_Outptr_opt_ void** ppvDebug);

D3D12_XS_API HRESULT WINAPI D3D12SerializeRootSignature(
    _In_ const D3D12_ROOT_SIGNATURE_DESC* pRootSignature,
    _In_ D3D_ROOT_SIGNATURE_VERSION Version,
    _Out_ ID3DBlob** ppBlob,
    _Always_(_Outptr_opt_result_maybenull_) ID3DBlob** ppErrorBlob);

D3D12_XS_API HRESULT WINAPI D3D12SerializeVersionedRootSignature(
    _In_ const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* pRootSignature,
    _Out_ ID3DBlob** ppBlob,
    _Always_(_Outptr_opt_result_maybenull_) ID3DBlob** ppErrorBlob);

// ------------------------------------------------------------------
// Xbox-specific exports
// ------------------------------------------------------------------
D3D12_XS_API HRESULT WINAPI D3D12XboxCreateDevice(
    _In_opt_ IUnknown* pAdapter,
    _In_ const D3D12XBOX_CREATE_DEVICE_PARAMETERS* pParameters,
    _In_ REFIID riid,
    _COM_Outptr_opt_ void** ppDevice);

D3D12_XS_API HRESULT WINAPI D3D12XboxEnableMemoryProfiling(BOOL Enable);

D3D12_XS_API UINT WINAPI D3D12XboxGetProcessDebugFlags(void);
D3D12_XS_API void  WINAPI D3D12XboxSetProcessDebugFlags(UINT Flags);

D3D12_XS_API HRESULT WINAPI D3D12XboxUnloadDriverModule(void);

// Virtual-memory configuration (console-only contract)
D3D12_XS_API HRESULT WINAPI D3DConfigureVirtualMemory(_In_opt_ void* pConfig);

// CPU cache flush (console hardware specific)
D3D12_XS_API void WINAPI D3DFlushEntireCpuCache(void);

} // extern "C"
