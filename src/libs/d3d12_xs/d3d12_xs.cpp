#define D3D12_XS_EXPORTS
#include "d3d12_xs.h"

#include <atomic>
#include <mutex>

// ------------------------------------------------------------------
// Lazy loader for the real desktop d3d12.dll
// ------------------------------------------------------------------
namespace {

HMODULE g_hD3D12 = nullptr;
std::once_flag g_loadOnce;

using PFN_D3D10CreateBlob                          = decltype(&D3D10CreateBlob);
using PFN_D3D12CreateDevice                        = decltype(&D3D12CreateDevice);
using PFN_D3D12CreateRootSignatureDeserializer     = decltype(&D3D12CreateRootSignatureDeserializer);
using PFN_D3D12CreateVersionedRootSignatureDeserializer = decltype(&D3D12CreateVersionedRootSignatureDeserializer);
using PFN_D3D12EnableExperimentalFeatures          = decltype(&D3D12EnableExperimentalFeatures);
using PFN_D3D12GetDebugInterface                   = decltype(&D3D12GetDebugInterface);
using PFN_D3D12SerializeRootSignature              = decltype(&D3D12SerializeRootSignature);
using PFN_D3D12SerializeVersionedRootSignature     = decltype(&D3D12SerializeVersionedRootSignature);

PFN_D3D10CreateBlob                          Real_D3D10CreateBlob = nullptr;
PFN_D3D12CreateDevice                        Real_D3D12CreateDevice = nullptr;
PFN_D3D12CreateRootSignatureDeserializer     Real_D3D12CreateRootSignatureDeserializer = nullptr;
PFN_D3D12CreateVersionedRootSignatureDeserializer Real_D3D12CreateVersionedRootSignatureDeserializer = nullptr;
PFN_D3D12EnableExperimentalFeatures          Real_D3D12EnableExperimentalFeatures = nullptr;
PFN_D3D12GetDebugInterface                   Real_D3D12GetDebugInterface = nullptr;
PFN_D3D12SerializeRootSignature              Real_D3D12SerializeRootSignature = nullptr;
PFN_D3D12SerializeVersionedRootSignature     Real_D3D12SerializeVersionedRootSignature = nullptr;

void LoadRealD3D12()
{
    // Prefer the system copy so we never pick up a side-by-side Agility SDK
    // that the host process already configured.
    g_hD3D12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g_hD3D12)
        return;

    Real_D3D10CreateBlob = reinterpret_cast<PFN_D3D10CreateBlob>(
        GetProcAddress(g_hD3D12, "D3D10CreateBlob"));
    Real_D3D12CreateDevice = reinterpret_cast<PFN_D3D12CreateDevice>(
        GetProcAddress(g_hD3D12, "D3D12CreateDevice"));
    Real_D3D12CreateRootSignatureDeserializer = reinterpret_cast<PFN_D3D12CreateRootSignatureDeserializer>(
        GetProcAddress(g_hD3D12, "D3D12CreateRootSignatureDeserializer"));
    Real_D3D12CreateVersionedRootSignatureDeserializer = reinterpret_cast<PFN_D3D12CreateVersionedRootSignatureDeserializer>(
        GetProcAddress(g_hD3D12, "D3D12CreateVersionedRootSignatureDeserializer"));
    Real_D3D12EnableExperimentalFeatures = reinterpret_cast<PFN_D3D12EnableExperimentalFeatures>(
        GetProcAddress(g_hD3D12, "D3D12EnableExperimentalFeatures"));
    Real_D3D12GetDebugInterface = reinterpret_cast<PFN_D3D12GetDebugInterface>(
        GetProcAddress(g_hD3D12, "D3D12GetDebugInterface"));
    Real_D3D12SerializeRootSignature = reinterpret_cast<PFN_D3D12SerializeRootSignature>(
        GetProcAddress(g_hD3D12, "D3D12SerializeRootSignature"));
    Real_D3D12SerializeVersionedRootSignature = reinterpret_cast<PFN_D3D12SerializeVersionedRootSignature>(
        GetProcAddress(g_hD3D12, "D3D12SerializeVersionedRootSignature"));
}

void EnsureLoaded()
{
    std::call_once(g_loadOnce, LoadRealD3D12);
}

// Simple process-local storage for the Xbox debug-flag APIs
std::atomic<UINT> g_ProcessDebugFlags{0};

} // namespace

// ------------------------------------------------------------------
// DllMain – minimal, just ensures we can free the real module on unload
// ------------------------------------------------------------------
BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        break;
    case DLL_PROCESS_DETACH:
        if (g_hD3D12)
        {
            FreeLibrary(g_hD3D12);
            g_hD3D12 = nullptr;
        }
        break;
    }
    return TRUE;
}

// ------------------------------------------------------------------
// Standard forwards
// ------------------------------------------------------------------
extern "C" HRESULT WINAPI D3D10CreateBlob(SIZE_T NumBytes, LPD3D10BLOB* ppBuffer)
{
    EnsureLoaded();
    if (!Real_D3D10CreateBlob) return E_FAIL;
    return Real_D3D10CreateBlob(NumBytes, ppBuffer);
}

extern "C" HRESULT WINAPI D3D12CreateDevice(
    IUnknown* pAdapter, D3D_FEATURE_LEVEL MinimumFeatureLevel,
    REFIID riid, void** ppDevice)
{
    EnsureLoaded();
    if (!Real_D3D12CreateDevice) return E_FAIL;
    return Real_D3D12CreateDevice(pAdapter, MinimumFeatureLevel, riid, ppDevice);
}

extern "C" HRESULT WINAPI D3D12CreateRootSignatureDeserializer(
    LPCVOID pSrcData, SIZE_T SrcDataSizeInBytes,
    REFIID pRootSignatureDeserializerInterface, void** ppRootSignatureDeserializer)
{
    EnsureLoaded();
    if (!Real_D3D12CreateRootSignatureDeserializer) return E_FAIL;
    return Real_D3D12CreateRootSignatureDeserializer(
        pSrcData, SrcDataSizeInBytes, pRootSignatureDeserializerInterface, ppRootSignatureDeserializer);
}

extern "C" HRESULT WINAPI D3D12CreateVersionedRootSignatureDeserializer(
    LPCVOID pSrcData, SIZE_T SrcDataSizeInBytes,
    REFIID pRootSignatureDeserializerInterface, void** ppRootSignatureDeserializer)
{
    EnsureLoaded();
    if (!Real_D3D12CreateVersionedRootSignatureDeserializer) return E_FAIL;
    return Real_D3D12CreateVersionedRootSignatureDeserializer(
        pSrcData, SrcDataSizeInBytes, pRootSignatureDeserializerInterface, ppRootSignatureDeserializer);
}

extern "C" HRESULT WINAPI D3D12EnableExperimentalFeatures(
    UINT NumFeatures, const IID* pIIDs,
    void* pConfigurationStructs, UINT* pConfigurationStructSizes)
{
    EnsureLoaded();
    if (!Real_D3D12EnableExperimentalFeatures) return E_FAIL;
    return Real_D3D12EnableExperimentalFeatures(
        NumFeatures, pIIDs, pConfigurationStructs, pConfigurationStructSizes);
}

extern "C" HRESULT WINAPI D3D12GetDebugInterface(REFIID riid, void** ppvDebug)
{
    EnsureLoaded();
    if (!Real_D3D12GetDebugInterface) return E_FAIL;
    return Real_D3D12GetDebugInterface(riid, ppvDebug);
}

extern "C" HRESULT WINAPI D3D12SerializeRootSignature(
    const D3D12_ROOT_SIGNATURE_DESC* pRootSignature,
    D3D_ROOT_SIGNATURE_VERSION Version,
    ID3DBlob** ppBlob, ID3DBlob** ppErrorBlob)
{
    EnsureLoaded();
    if (!Real_D3D12SerializeRootSignature) return E_FAIL;
    return Real_D3D12SerializeRootSignature(pRootSignature, Version, ppBlob, ppErrorBlob);
}

extern "C" HRESULT WINAPI D3D12SerializeVersionedRootSignature(
    const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* pRootSignature,
    ID3DBlob** ppBlob, ID3DBlob** ppErrorBlob)
{
    EnsureLoaded();
    if (!Real_D3D12SerializeVersionedRootSignature) return E_FAIL;
    return Real_D3D12SerializeVersionedRootSignature(pRootSignature, ppBlob, ppErrorBlob);
}

// ------------------------------------------------------------------
// Xbox-specific implementations
// ------------------------------------------------------------------

// Primary mapping: Xbox device creation → desktop D3D12CreateDevice
extern "C" HRESULT WINAPI D3D12XboxCreateDevice(
    IUnknown* pAdapter,
    const D3D12XBOX_CREATE_DEVICE_PARAMETERS* pParameters,
    REFIID riid,
    void** ppDevice)
{
    EnsureLoaded();
    if (!Real_D3D12CreateDevice)
        return E_FAIL;

    // Optional: honour the debug-layer request from the Xbox parameters
    if (pParameters &&
        (pParameters->ProcessDebugFlags & D3D12XBOX_PROCESS_DEBUG_FLAG_DEBUG_LAYER_ENABLED))
    {
        ID3D12Debug* debug = nullptr;
        if (SUCCEEDED(Real_D3D12GetDebugInterface(IID_PPV_ARGS(&debug))) && debug)
        {
            debug->EnableDebugLayer();
            debug->Release();
        }
        g_ProcessDebugFlags.fetch_or(D3D12XBOX_PROCESS_DEBUG_FLAG_DEBUG_LAYER_ENABLED);
    }

    // Most titles pass nullptr for the adapter; desktop CreateDevice accepts it.
    // Feature level 12_0 is the safe baseline that every modern GPU supports.
    // Higher levels can be requested by the caller later via CheckFeatureSupport.
    return Real_D3D12CreateDevice(
        pAdapter,
        D3D_FEATURE_LEVEL_12_0,
        riid,
        ppDevice);
}

// Memory-profiling hooks – pure no-ops on desktop
extern "C" HRESULT WINAPI D3D12XboxEnableMemoryProfiling(BOOL /*Enable*/)
{
    // Console memory-profiling infrastructure does not exist on Windows.
    // Returning S_OK keeps titles that call this at startup from aborting.
    return S_OK;
}

extern "C" UINT WINAPI D3D12XboxGetProcessDebugFlags(void)
{
    return g_ProcessDebugFlags.load(std::memory_order_relaxed);
}

extern "C" void WINAPI D3D12XboxSetProcessDebugFlags(UINT Flags)
{
    g_ProcessDebugFlags.store(Flags, std::memory_order_relaxed);
    // Future enhancement: if Flags contains the debug-layer bit, call
    // D3D12GetDebugInterface + EnableDebugLayer (only legal before CreateDevice).
}

extern "C" HRESULT WINAPI D3D12XboxUnloadDriverModule(void)
{
    // No equivalent on desktop; the D3D12 runtime is process-lifetime.
    return S_OK;
}

// Virtual-memory configuration (called very early by many Scarlett titles)
extern "C" HRESULT WINAPI D3DConfigureVirtualMemory(void* /*pConfig*/)
{
    // On Xbox this reserves large GPU-VA ranges and sets up the title’s
    // custom memory manager.  On Windows the OS + D3D12 runtime already
    // manage the GPU virtual address space.  A production Maurebox layer
    // would parse the config struct and issue VirtualAlloc / CreateHeap
    // reservations, but for a first-stage shim a successful no-op is
    // sufficient to let the title continue.
    return S_OK;
}

// Full CPU-cache flush – meaningless on x86/x64
extern "C" void WINAPI D3DFlushEntireCpuCache(void)
{
    // Xbox hardware can issue a global cache flush.  On desktop the
    // memory model already guarantees the necessary coherency for
    // D3D12 usage.  Empty body is the correct high-performance choice.
}
