#pragma once

#include <windows.h>
#include <cstdint>

#ifdef XMEM_EXPORTS
#define XMEM_API __declspec(dllexport)
#else
#define XMEM_API __declspec(dllimport)
#endif

// Common Xbox memory attributes / flags (subset used by titles)
enum XMEM_FLAGS : uint32_t {
    XMEM_FLAG_NONE              = 0,
    XMEM_FLAG_ZERO_MEMORY       = 0x00000001,
    XMEM_FLAG_LARGE_PAGES       = 0x00000002,
    XMEM_FLAG_PHYSICAL          = 0x00000004,
    XMEM_FLAG_TITLE             = 0x00000008,
    XMEM_FLAG_GRAPHICS          = 0x00000010,
    XMEM_FLAG_TOOL              = 0x00000020,
    // ... additional bits exist
};

// Opaque handles / tags used by the API
using XMemTag          = uint32_t;
using XMemHeapHandle   = void*;
using XMemPhysicalPage = size_t;   // 64 KiB page numbers on console

extern "C" {

// ------------------------------------------------------------------
// Primary allocation / free
// ------------------------------------------------------------------
XMEM_API void*  WINAPI XMemAlloc(size_t size, uint32_t attributes, XMemTag tag);
XMEM_API void*  WINAPI XMemAllocDefault(size_t size);
XMEM_API void   WINAPI XMemFree(void* p, uint32_t attributes);
XMEM_API void   WINAPI XMemFreeDefault(void* p);

// ------------------------------------------------------------------
// Physical pages (console 64 KiB granularity)
// ------------------------------------------------------------------
XMEM_API BOOL   WINAPI XMemAllocatePhysicalPages(size_t pageCount, XMemPhysicalPage* outPages);
XMEM_API BOOL   WINAPI XMemFreePhysicalPages(size_t pageCount, const XMemPhysicalPage* pages);
XMEM_API BOOL   WINAPI XMemMapPhysicalPages(void* virtualAddress, size_t pageCount,
                                            const XMemPhysicalPage* pages, uint32_t protect);
XMEM_API BOOL   WINAPI XMemMapPhysicalPagesScatter(void* virtualAddress, size_t pageCount,
                                                   const XMemPhysicalPage* pages, uint32_t protect);

// ------------------------------------------------------------------
// Virtual memory
// ------------------------------------------------------------------
XMEM_API void*  WINAPI XMemVirtualAlloc(void* address, size_t size, uint32_t allocationType,
                                        uint32_t protect, uint32_t xmemFlags);
XMEM_API SIZE_T WINAPI XMemVirtualQuery(const void* address, PMEMORY_BASIC_INFORMATION buffer, SIZE_T length);

// ------------------------------------------------------------------
// Win32-style heaps & title heap
// ------------------------------------------------------------------
XMEM_API HANDLE WINAPI XMemCreateWin32Heap(DWORD options, SIZE_T initialSize, SIZE_T maximumSize);
XMEM_API HANDLE WINAPI XMemGetTitleHeap(void);
XMEM_API BOOL   WINAPI XMemSetWin32HeapName(HANDLE heap, const char* name);
XMEM_API BOOL   WINAPI XMemGetWin32HeapName(HANDLE heap, char* buffer, size_t bufferSize);
XMEM_API BOOL   WINAPI XMemGetWin32HeapStatistics(HANDLE heap, void* stats); // opaque stats blob

// ------------------------------------------------------------------
// Statistics / hysteresis / options
// ------------------------------------------------------------------
XMEM_API BOOL   WINAPI XMemGetAllocationStatistics(void* stats);
XMEM_API BOOL   WINAPI XMemGetWorkingSetStatistics(void* stats);
XMEM_API BOOL   WINAPI XMemGetPhysicalMemoryLayout(void* layout);
XMEM_API BOOL   WINAPI XMemGetAllocationHysteresis(void* hysteresis);
XMEM_API BOOL   WINAPI XMemSetAllocationHysteresis(const void* hysteresis);
XMEM_API BOOL   WINAPI XMemSetOption(uint32_t option, uint64_t value);
XMEM_API BOOL   WINAPI XMemIsToolsMemAvailable(void);
XMEM_API BOOL   WINAPI XMemPreallocateFreeSpace(size_t bytes);

// ------------------------------------------------------------------
// Tags & transfer
// ------------------------------------------------------------------
XMEM_API XMemTag WINAPI XMemMakeTag(uint32_t component, uint32_t object);
XMEM_API BOOL     WINAPI XMemTransferMemory(void* dst, const void* src, size_t size);

// ------------------------------------------------------------------
// Hooks
// ------------------------------------------------------------------
typedef void* (WINAPI *XMemAllocHook)(size_t size, uint32_t attributes, XMemTag tag, void* context);
typedef void  (WINAPI *XMemFreeHook)(void* p, uint32_t attributes, void* context);

XMEM_API BOOL WINAPI XMemSetAllocationHooks(XMemAllocHook allocHook, XMemFreeHook freeHook, void* context);
XMEM_API BOOL WINAPI XMemSetWin32HeapTrackingHooks(void* /*hooks*/); // rarely used; stub

} // extern "C"
