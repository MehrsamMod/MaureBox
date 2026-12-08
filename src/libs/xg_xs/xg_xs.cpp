#define XG_XS_EXPORTS
#include "xg_xs.h"

#include <atomic>
#include <mutex>
#include <cstring>
#include <algorithm>

// ------------------------------------------------------------------
// Minimal internal layout structure (enough for titles that only read size/alignment)
// ------------------------------------------------------------------
struct XG_TEXTURE_LAYOUT {
    uint64_t SizeBytes;
    uint32_t Alignment;
    uint32_t RowPitch;
    uint32_t SlicePitch;
    uint32_t SwizzleMode;
    uint32_t TileMode;
    // real structure is larger; pad so titles reading further don’t crash immediately
    uint8_t  Reserved[64];
};

struct XG_TILE_SHAPE {
    uint32_t Width;
    uint32_t Height;
    uint32_t Depth;
    uint32_t BytesPerElement;
};

// Very simple reference-counted computer object
struct XG_TEXTURE_COMPUTER {
    std::atomic<int32_t> RefCount{1};
    XG_TEXTURE_LAYOUT    Layout{};
};

struct XG_BVH_COMPUTER {
    std::atomic<int32_t> RefCount{1};
};

// ------------------------------------------------------------------
// Global state
// ------------------------------------------------------------------
namespace {

std::atomic<int>        g_initCount{0};
std::mutex              g_lock;
XG_HARDWARE_VERSION     g_hwVersion = XG_HARDWARE_VERSION_SCARLETT;
bool                    g_exclusiveLocking = false;
CRITICAL_SECTION        g_cs;

uint32_t BytesPerPixel(DXGI_FORMAT fmt)
{
    switch (fmt)
    {
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_A8_UNORM:               return 1;
    case DXGI_FORMAT_R8G8_UNORM:
    case DXGI_FORMAT_B5G6R5_UNORM:
    case DXGI_FORMAT_B5G5R5A1_UNORM:         return 2;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R16G16_FLOAT:
    case DXGI_FORMAT_D24_UNORM_S8_UINT:      return 4;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R32G32_FLOAT:           return 8;
    case DXGI_FORMAT_R32G32B32A32_FLOAT:     return 16;
    case DXGI_FORMAT_BC1_UNORM:
    case DXGI_FORMAT_BC1_UNORM_SRGB:
    case DXGI_FORMAT_BC4_UNORM:              return 8;   // block
    case DXGI_FORMAT_BC2_UNORM:
    case DXGI_FORMAT_BC3_UNORM:
    case DXGI_FORMAT_BC5_UNORM:
    case DXGI_FORMAT_BC6H_UF16:
    case DXGI_FORMAT_BC7_UNORM:              return 16;  // block
    default:                                 return 4;
    }
}

bool IsBlockCompressed(DXGI_FORMAT fmt)
{
    return (fmt >= DXGI_FORMAT_BC1_TYPELESS && fmt <= DXGI_FORMAT_BC7_UNORM_SRGB);
}

void FillLinearLayout(XG_TEXTURE_LAYOUT* p, uint32_t w, uint32_t h, uint32_t d,
                      DXGI_FORMAT fmt, uint32_t mips, uint32_t arrays)
{
    memset(p, 0, sizeof(*p));
    uint32_t bpp = BytesPerPixel(fmt);
    bool bc = IsBlockCompressed(fmt);

    uint32_t blockW = bc ? 4 : 1;
    uint32_t blockH = bc ? 4 : 1;

    uint64_t total = 0;
    uint32_t maxRowPitch = 0;

    for (uint32_t a = 0; a < arrays; ++a)
    {
        uint32_t mw = w, mh = h, md = d;
        for (uint32_t m = 0; m < mips; ++m)
        {
            uint32_t blocksX = (mw + blockW - 1) / blockW;
            uint32_t blocksY = (mh + blockH - 1) / blockH;
            uint32_t rowPitch = blocksX * bpp;
            uint32_t slicePitch = rowPitch * blocksY;
            total += uint64_t(slicePitch) * md;
            maxRowPitch = (std::max)(maxRowPitch, rowPitch);

            mw = (std::max)(1u, mw >> 1);
            mh = (std::max)(1u, mh >> 1);
            md = (std::max)(1u, md >> 1);
        }
    }

    p->SizeBytes   = total;
    p->Alignment   = 256;               // common D3D12 requirement
    p->RowPitch    = maxRowPitch;
    p->SlicePitch  = maxRowPitch;       // simplified
    p->SwizzleMode = XG_SWIZZLE_MODE_LINEAR;
    p->TileMode    = 0;
}

} // namespace

// ------------------------------------------------------------------
// DllMain
// ------------------------------------------------------------------
BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);
        InitializeCriticalSection(&g_cs);
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        DeleteCriticalSection(&g_cs);
    }
    return TRUE;
}

// ------------------------------------------------------------------
// Library lifetime
// ------------------------------------------------------------------
extern "C" HRESULT WINAPI XGInitializeLibrary(void)
{
    g_initCount.fetch_add(1);
    return S_OK;
}

extern "C" void WINAPI XGTerminateLibrary(void)
{
    g_initCount.fetch_sub(1);
}

extern "C" HRESULT WINAPI XGSetHardwareVersion(XG_HARDWARE_VERSION version)
{
    g_hwVersion = version;
    return S_OK;
}

extern "C" HRESULT WINAPI XGEnableExclusiveLocking(BOOL enable)
{
    g_exclusiveLocking = (enable != FALSE);
    return S_OK;
}

extern "C" void WINAPI XGEnterExclusiveLock(void)
{
    if (g_exclusiveLocking)
        EnterCriticalSection(&g_cs);
}

extern "C" void WINAPI XGLeaveExclusiveLock(void)
{
    if (g_exclusiveLocking)
        LeaveCriticalSection(&g_cs);
}

// ------------------------------------------------------------------
// Layout helpers – return linear layouts (safe default)
// ------------------------------------------------------------------
extern "C" HRESULT WINAPI XGComputeBufferLayout(uint64_t sizeInBytes, uint32_t alignment,
                                                XG_TEXTURE_LAYOUT* pLayout)
{
    if (!pLayout) return E_POINTER;
    memset(pLayout, 0, sizeof(*pLayout));
    pLayout->SizeBytes = sizeInBytes;
    pLayout->Alignment = alignment ? alignment : 256;
    pLayout->SwizzleMode = XG_SWIZZLE_MODE_LINEAR;
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeTexture1DLayout(
    uint32_t width, DXGI_FORMAT format, uint32_t mipLevels, uint32_t arraySize,
    uint32_t /*sampleCount*/, uint32_t /*flags*/, XG_TEXTURE_LAYOUT* pLayout)
{
    if (!pLayout) return E_POINTER;
    FillLinearLayout(pLayout, width, 1, 1, format, mipLevels ? mipLevels : 1, arraySize ? arraySize : 1);
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeTexture2DLayout(
    uint32_t width, uint32_t height, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t arraySize, uint32_t /*sampleCount*/,
    uint32_t /*flags*/, XG_TEXTURE_LAYOUT* pLayout)
{
    if (!pLayout) return E_POINTER;
    FillLinearLayout(pLayout, width, height, 1, format, mipLevels ? mipLevels : 1, arraySize ? arraySize : 1);
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeTexture3DLayout(
    uint32_t width, uint32_t height, uint32_t depth, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t /*flags*/, XG_TEXTURE_LAYOUT* pLayout)
{
    if (!pLayout) return E_POINTER;
    FillLinearLayout(pLayout, width, height, depth, format, mipLevels ? mipLevels : 1, 1);
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeTileShape(DXGI_FORMAT format, uint32_t /*sampleCount*/,
                                             XG_TILE_SHAPE* pTileShape)
{
    if (!pTileShape) return E_POINTER;
    pTileShape->Width  = IsBlockCompressed(format) ? 4 : 1;
    pTileShape->Height = IsBlockCompressed(format) ? 4 : 1;
    pTileShape->Depth  = 1;
    pTileShape->BytesPerElement = BytesPerPixel(format);
    return S_OK;
}

// ------------------------------------------------------------------
// Optimal / suggest / validate – return safe defaults
// ------------------------------------------------------------------
extern "C" HRESULT WINAPI XGComputeOptimalSwizzleMode(
    DXGI_FORMAT /*format*/, uint32_t /*w*/, uint32_t /*h*/,
    uint32_t /*d*/, uint32_t /*samples*/, uint32_t* pSwizzleMode)
{
    if (!pSwizzleMode) return E_POINTER;
    *pSwizzleMode = XG_SWIZZLE_MODE_64KB_S;   // most common Scarlett choice
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeOptimalTileMode(
    DXGI_FORMAT /*format*/, uint32_t /*w*/, uint32_t /*h*/,
    uint32_t /*d*/, uint32_t /*samples*/, uint32_t* pTileMode)
{
    if (!pTileMode) return E_POINTER;
    *pTileMode = 0; // linear / standard
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeOptimalDepthStencilSwizzleMode(
    DXGI_FORMAT /*format*/, uint32_t /*w*/, uint32_t /*h*/,
    uint32_t /*samples*/, uint32_t* pSwizzleMode)
{
    if (!pSwizzleMode) return E_POINTER;
    *pSwizzleMode = XG_SWIZZLE_MODE_64KB_S;
    return S_OK;
}

extern "C" HRESULT WINAPI XGComputeOptimalDepthStencilTileModes(
    DXGI_FORMAT /*format*/, uint32_t /*w*/, uint32_t /*h*/,
    uint32_t /*samples*/, uint32_t* pTileMode, uint32_t* pSwizzleMode)
{
    if (pTileMode)    *pTileMode    = 0;
    if (pSwizzleMode) *pSwizzleMode = XG_SWIZZLE_MODE_64KB_S;
    return S_OK;
}

extern "C" HRESULT WINAPI XGSuggestSwizzleMode(
    DXGI_FORMAT /*format*/, uint32_t /*w*/, uint32_t /*h*/, uint32_t* pSwizzleMode)
{
    if (!pSwizzleMode) return E_POINTER;
    *pSwizzleMode = XG_SWIZZLE_MODE_64KB_S;
    return S_OK;
}

extern "C" HRESULT WINAPI XGValidateDepthStencilSwizzleMode(
    DXGI_FORMAT /*format*/, uint32_t /*mode*/, BOOL* pValid)
{
    if (!pValid) return E_POINTER;
    *pValid = TRUE;
    return S_OK;
}

extern "C" HRESULT WINAPI XGValidateDepthStencilTileMode(
    DXGI_FORMAT /*format*/, uint32_t /*mode*/, BOOL* pValid)
{
    if (!pValid) return E_POINTER;
    *pValid = TRUE;
    return S_OK;
}

// ------------------------------------------------------------------
// Texture computer factories
// ------------------------------------------------------------------
static HRESULT CreateComputerFromLayout(const XG_TEXTURE_LAYOUT* pLayout, XG_TEXTURE_COMPUTER** pp)
{
    if (!pp) return E_POINTER;
    auto* c = new (std::nothrow) XG_TEXTURE_COMPUTER();
    if (!c) return E_OUTOFMEMORY;
    if (pLayout) c->Layout = *pLayout;
    *pp = c;
    return S_OK;
}

extern "C" HRESULT WINAPI XGCreateTextureComputer(const XG_TEXTURE_LAYOUT* pLayout,
                                                  XG_TEXTURE_COMPUTER** ppComputer)
{
    return CreateComputerFromLayout(pLayout, ppComputer);
}

extern "C" HRESULT WINAPI XGCreateTexture1DComputer(
    uint32_t width, DXGI_FORMAT format, uint32_t mipLevels, XG_TEXTURE_COMPUTER** ppComputer)
{
    XG_TEXTURE_LAYOUT layout{};
    XGComputeTexture1DLayout(width, format, mipLevels, 1, 1, 0, &layout);
    return CreateComputerFromLayout(&layout, ppComputer);
}

extern "C" HRESULT WINAPI XGCreateTexture2DComputer(
    uint32_t width, uint32_t height, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t arraySize, XG_TEXTURE_COMPUTER** ppComputer)
{
    XG_TEXTURE_LAYOUT layout{};
    XGComputeTexture2DLayout(width, height, format, mipLevels, arraySize, 1, 0, &layout);
    return CreateComputerFromLayout(&layout, ppComputer);
}

extern "C" HRESULT WINAPI XGCreateTexture3DComputer(
    uint32_t width, uint32_t height, uint32_t depth, DXGI_FORMAT format,
    uint32_t mipLevels, XG_TEXTURE_COMPUTER** ppComputer)
{
    XG_TEXTURE_LAYOUT layout{};
    XGComputeTexture3DLayout(width, height, depth, format, mipLevels, 0, &layout);
    return CreateComputerFromLayout(&layout, ppComputer);
}

extern "C" HRESULT WINAPI XGCreateTextureComputerFromDescriptor(
    const D3D12_RESOURCE_DESC* pDesc, XG_TEXTURE_COMPUTER** ppComputer)
{
    if (!pDesc) return E_POINTER;
    XG_TEXTURE_LAYOUT layout{};
    switch (pDesc->Dimension)
    {
    case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
        XGComputeTexture1DLayout((uint32_t)pDesc->Width, pDesc->Format,
                                 pDesc->MipLevels, pDesc->DepthOrArraySize, 1, 0, &layout);
        break;
    case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
        XGComputeTexture2DLayout((uint32_t)pDesc->Width, pDesc->Height, pDesc->Format,
                                 pDesc->MipLevels, pDesc->DepthOrArraySize, 1, 0, &layout);
        break;
    case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
        XGComputeTexture3DLayout((uint32_t)pDesc->Width, pDesc->Height, pDesc->DepthOrArraySize,
                                 pDesc->Format, pDesc->MipLevels, 0, &layout);
        break;
    default:
        return E_INVALIDARG;
    }
    return CreateComputerFromLayout(&layout, ppComputer);
}

extern "C" HRESULT WINAPI XGCreateTextureComputerWithPitch(
    const XG_TEXTURE_LAYOUT* pLayout, uint32_t rowPitch, XG_TEXTURE_COMPUTER** ppComputer)
{
    XG_TEXTURE_LAYOUT layout = pLayout ? *pLayout : XG_TEXTURE_LAYOUT{};
    layout.RowPitch = rowPitch;
    return CreateComputerFromLayout(&layout, ppComputer);
}

// ------------------------------------------------------------------
// BVH computers (stubs)
// ------------------------------------------------------------------
extern "C" HRESULT WINAPI XGCreateBVHComputer(XG_BVH_COMPUTER** ppComputer)
{
    if (!ppComputer) return E_POINTER;
    *ppComputer = new (std::nothrow) XG_BVH_COMPUTER();
    return *ppComputer ? S_OK : E_OUTOFMEMORY;
}

extern "C" HRESULT WINAPI XGCreateBVHComputer2(uint32_t /*flags*/, XG_BVH_COMPUTER** ppComputer)
{
    return XGCreateBVHComputer(ppComputer);
}

// ------------------------------------------------------------------
// DirectStorage shuffle – identity for now
// ------------------------------------------------------------------
extern "C" HRESULT WINAPI XGShuffleTextureBufferForDirectStorage(
    void* pDst, const void* pSrc, size_t sizeInBytes, const XG_TEXTURE_LAYOUT* /*pLayout*/)
{
    if (!pDst || !pSrc) return E_POINTER;
    if (pDst != pSrc)
        memcpy(pDst, pSrc, sizeInBytes);
    return S_OK;
}
