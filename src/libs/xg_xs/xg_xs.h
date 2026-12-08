#pragma once

#include <windows.h>
#include <cstdint>
#include <d3d12.h>          // for DXGI_FORMAT etc.

#ifdef XG_XS_EXPORTS
#define XG_API __declspec(dllexport)
#else
#define XG_API __declspec(dllimport)
#endif

// Forward declarations of opaque Xbox types
struct XG_TEXTURE_LAYOUT;
struct XG_TILE_SHAPE;
struct XG_SWIZZLE_MODE;
struct XG_TEXTURE_COMPUTER;          // interface-like object
struct XG_BVH_COMPUTER;

// Common enums (subset observed in public RE / samples)
enum XG_HARDWARE_VERSION : uint32_t {
    XG_HARDWARE_VERSION_SCARLETT = 2,   // Series X|S
    XG_HARDWARE_VERSION_UNKNOWN  = 0
};

enum XG_SWIZZLE_MODE_VALUE : uint32_t {
    XG_SWIZZLE_MODE_LINEAR       = 0,
    XG_SWIZZLE_MODE_64KB_S       = 1,   // common Scarlett default
    XG_SWIZZLE_MODE_1D_THIN      = 2,
    // … more exist
};

extern "C" {

// ------------------------------------------------------------------
// Library lifetime
// ------------------------------------------------------------------
XG_API HRESULT WINAPI XGInitializeLibrary(void);
XG_API void    WINAPI XGTerminateLibrary(void);
XG_API HRESULT WINAPI XGSetHardwareVersion(XG_HARDWARE_VERSION version);
XG_API HRESULT WINAPI XGEnableExclusiveLocking(BOOL enable);
XG_API void    WINAPI XGEnterExclusiveLock(void);
XG_API void    WINAPI XGLeaveExclusiveLock(void);

// ------------------------------------------------------------------
// Layout / tile / swizzle computation
// ------------------------------------------------------------------
XG_API HRESULT WINAPI XGComputeBufferLayout(
    uint64_t sizeInBytes,
    uint32_t alignment,
    XG_TEXTURE_LAYOUT* pLayout);

XG_API HRESULT WINAPI XGComputeTexture1DLayout(
    uint32_t width, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t arraySize,
    uint32_t sampleCount, uint32_t flags,
    XG_TEXTURE_LAYOUT* pLayout);

XG_API HRESULT WINAPI XGComputeTexture2DLayout(
    uint32_t width, uint32_t height, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t arraySize,
    uint32_t sampleCount, uint32_t flags,
    XG_TEXTURE_LAYOUT* pLayout);

XG_API HRESULT WINAPI XGComputeTexture3DLayout(
    uint32_t width, uint32_t height, uint32_t depth, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t flags,
    XG_TEXTURE_LAYOUT* pLayout);

XG_API HRESULT WINAPI XGComputeTileShape(
    DXGI_FORMAT format, uint32_t sampleCount,
    XG_TILE_SHAPE* pTileShape);

XG_API HRESULT WINAPI XGComputeOptimalSwizzleMode(
    DXGI_FORMAT format, uint32_t width, uint32_t height,
    uint32_t depthOrArray, uint32_t sampleCount,
    uint32_t* pSwizzleMode);

XG_API HRESULT WINAPI XGComputeOptimalTileMode(
    DXGI_FORMAT format, uint32_t width, uint32_t height,
    uint32_t depthOrArray, uint32_t sampleCount,
    uint32_t* pTileMode);

XG_API HRESULT WINAPI XGComputeOptimalDepthStencilSwizzleMode(
    DXGI_FORMAT format, uint32_t width, uint32_t height,
    uint32_t sampleCount, uint32_t* pSwizzleMode);

XG_API HRESULT WINAPI XGComputeOptimalDepthStencilTileModes(
    DXGI_FORMAT format, uint32_t width, uint32_t height,
    uint32_t sampleCount, uint32_t* pTileMode, uint32_t* pSwizzleMode);

XG_API HRESULT WINAPI XGSuggestSwizzleMode(
    DXGI_FORMAT format, uint32_t width, uint32_t height,
    uint32_t* pSwizzleMode);

XG_API HRESULT WINAPI XGValidateDepthStencilSwizzleMode(
    DXGI_FORMAT format, uint32_t swizzleMode, BOOL* pValid);

XG_API HRESULT WINAPI XGValidateDepthStencilTileMode(
    DXGI_FORMAT format, uint32_t tileMode, BOOL* pValid);

// ------------------------------------------------------------------
// Texture computer objects (opaque)
// ------------------------------------------------------------------
XG_API HRESULT WINAPI XGCreateTextureComputer(
    const XG_TEXTURE_LAYOUT* pLayout, XG_TEXTURE_COMPUTER** ppComputer);

XG_API HRESULT WINAPI XGCreateTexture1DComputer(
    uint32_t width, DXGI_FORMAT format, uint32_t mipLevels,
    XG_TEXTURE_COMPUTER** ppComputer);

XG_API HRESULT WINAPI XGCreateTexture2DComputer(
    uint32_t width, uint32_t height, DXGI_FORMAT format,
    uint32_t mipLevels, uint32_t arraySize,
    XG_TEXTURE_COMPUTER** ppComputer);

XG_API HRESULT WINAPI XGCreateTexture3DComputer(
    uint32_t width, uint32_t height, uint32_t depth, DXGI_FORMAT format,
    uint32_t mipLevels, XG_TEXTURE_COMPUTER** ppComputer);

XG_API HRESULT WINAPI XGCreateTextureComputerFromDescriptor(
    const D3D12_RESOURCE_DESC* pDesc, XG_TEXTURE_COMPUTER** ppComputer);

XG_API HRESULT WINAPI XGCreateTextureComputerWithPitch(
    const XG_TEXTURE_LAYOUT* pLayout, uint32_t rowPitch,
    XG_TEXTURE_COMPUTER** ppComputer);

// ------------------------------------------------------------------
// BVH / ray-tracing helpers
// ------------------------------------------------------------------
XG_API HRESULT WINAPI XGCreateBVHComputer(XG_BVH_COMPUTER** ppComputer);
XG_API HRESULT WINAPI XGCreateBVHComputer2(uint32_t flags, XG_BVH_COMPUTER** ppComputer);

// ------------------------------------------------------------------
// DirectStorage helper
// ------------------------------------------------------------------
XG_API HRESULT WINAPI XGShuffleTextureBufferForDirectStorage(
    void* pDst, const void* pSrc, size_t sizeInBytes,
    const XG_TEXTURE_LAYOUT* pLayout);

} // extern "C"
