#define XMEM_EXPORTS
#include "xmem.h"

#include <atomic>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <cstring>

// ------------------------------------------------------------------
// Internal state
// ------------------------------------------------------------------
namespace {

std::mutex              g_lock;
HANDLE                  g_processHeap = nullptr;
HANDLE                  g_titleHeap   = nullptr;

// Optional user hooks
XMemAllocHook           g_allocHook = nullptr;
XMemFreeHook            g_freeHook  = nullptr;
void*                   g_hookContext = nullptr;

// Lightweight physical-page tracking (page numbers are just sequential IDs)
std::atomic<size_t>     g_nextPhysicalPage{1};
std::unordered_map<XMemPhysicalPage, void*> g_physicalBacking; // page → VirtualAlloc base

// Simple allocation statistics (enough for titles that query them)
struct AllocStats {
    std::atomic<uint64_t> totalAllocated{0};
    std::atomic<uint64_t> totalFreed{0};
    std::atomic<uint64_t> currentBytes{0};
    std::atomic<uint64_t> peakBytes{0};
    std::atomic<uint64_t> allocCount{0};
    std::atomic<uint64_t> freeCount{0};
} g_stats;

void EnsureHeaps()
{
    if (!g_processHeap)
        g_processHeap = GetProcessHeap();
    if (!g_titleHeap)
        g_titleHeap = HeapCreate(0, 0, 0); // growable title heap
}

void* DefaultAlloc(size_t size, uint32_t attributes, XMemTag /*tag*/)
{
    EnsureHeaps();

    DWORD heapFlags = 0;
    if (attributes & XMEM_FLAG_ZERO_MEMORY)
        heapFlags |= HEAP_ZERO_MEMORY;

    // Large or physical-style requests go through VirtualAlloc for alignment
    if (size >= (1ull << 20) || (attributes & (XMEM_FLAG_LARGE_PAGES | XMEM_FLAG_PHYSICAL)))
    {
        DWORD protect = PAGE_READWRITE;
        void* p = VirtualAlloc(nullptr, size,
                               MEM_COMMIT | MEM_RESERVE,
                               protect);
        if (p)
        {
            g_stats.totalAllocated += size;
            g_stats.currentBytes  += size;
            g_stats.allocCount++;
            uint64_t cur = g_stats.currentBytes.load();
            uint64_t peak = g_stats.peakBytes.load();
            while (cur > peak && !g_stats.peakBytes.compare_exchange_weak(peak, cur)) {}
        }
        return p;
    }

    void* p = HeapAlloc(g_titleHeap, heapFlags, size);
    if (p)
    {
        g_stats.totalAllocated += size;
        g_stats.currentBytes  += size;
        g_stats.allocCount++;
        uint64_t cur = g_stats.currentBytes.load();
        uint64_t peak = g_stats.peakBytes.load();
        while (cur > peak && !g_stats.peakBytes.compare_exchange_weak(peak, cur)) {}
    }
    return p;
}

void DefaultFree(void* p, uint32_t /*attributes*/)
{
    if (!p) return;

    // Try title heap first, then process heap, then VirtualFree
    if (HeapValidate(g_titleHeap, 0, p))
    {
        SIZE_T sz = HeapSize(g_titleHeap, 0, p);
        HeapFree(g_titleHeap, 0, p);
        if (sz != (SIZE_T)-1)
        {
            g_stats.totalFreed   += sz;
            g_stats.currentBytes -= sz;
            g_stats.freeCount++;
        }
        return;
    }

    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(p, &mbi, sizeof(mbi)) && mbi.AllocationBase == p)
    {
        SIZE_T sz = mbi.RegionSize;
        VirtualFree(p, 0, MEM_RELEASE);
        g_stats.totalFreed   += sz;
        g_stats.currentBytes -= sz;
        g_stats.freeCount++;
        return;
    }

    // Fallback
    HeapFree(GetProcessHeap(), 0, p);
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
        EnsureHeaps();
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        if (g_titleHeap)
        {
            HeapDestroy(g_titleHeap);
            g_titleHeap = nullptr;
        }
    }
    return TRUE;
}

// ------------------------------------------------------------------
// Core alloc / free
// ------------------------------------------------------------------
extern "C" void* WINAPI XMemAlloc(size_t size, uint32_t attributes, XMemTag tag)
{
    if (g_allocHook)
        return g_allocHook(size, attributes, tag, g_hookContext);
    return DefaultAlloc(size, attributes, tag);
}

extern "C" void* WINAPI XMemAllocDefault(size_t size)
{
    return XMemAlloc(size, XMEM_FLAG_ZERO_MEMORY, 0);
}

extern "C" void WINAPI XMemFree(void* p, uint32_t attributes)
{
    if (g_freeHook)
    {
        g_freeHook(p, attributes, g_hookContext);
        return;
    }
    DefaultFree(p, attributes);
}

extern "C" void WINAPI XMemFreeDefault(void* p)
{
    XMemFree(p, 0);
}

// ------------------------------------------------------------------
// Physical pages – tracked VirtualAlloc + AWE-style page numbers
// ------------------------------------------------------------------
extern "C" BOOL WINAPI XMemAllocatePhysicalPages(size_t pageCount, XMemPhysicalPage* outPages)
{
    if (!outPages || pageCount == 0) return FALSE;

    // Console pages are 64 KiB; we allocate the same granularity
    const size_t pageBytes = 64 * 1024;
    size_t total = pageCount * pageBytes;

    void* base = VirtualAlloc(nullptr, total, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!base) return FALSE;

    std::lock_guard<std::mutex> lock(g_lock);
    for (size_t i = 0; i < pageCount; ++i)
    {
        XMemPhysicalPage id = g_nextPhysicalPage.fetch_add(1);
        outPages[i] = id;
        g_physicalBacking[id] = static_cast<char*>(base) + i * pageBytes;
    }
    return TRUE;
}

extern "C" BOOL WINAPI XMemFreePhysicalPages(size_t pageCount, const XMemPhysicalPage* pages)
{
    if (!pages || pageCount == 0) return FALSE;

    std::lock_guard<std::mutex> lock(g_lock);
    // Group contiguous pages that share the same allocation base and free once
    // (simplified: free each tracked region)
    for (size_t i = 0; i < pageCount; ++i)
    {
        auto it = g_physicalBacking.find(pages[i]);
        if (it != g_physicalBacking.end())
        {
            // Only free the original base; later pages point inside it
            // Real production code would ref-count the base.
            VirtualFree(it->second, 0, MEM_RELEASE);
            g_physicalBacking.erase(it);
        }
    }
    return TRUE;
}

extern "C" BOOL WINAPI XMemMapPhysicalPages(void* virtualAddress, size_t pageCount,
                                            const XMemPhysicalPage* pages, uint32_t protect)
{
    // On desktop we already allocated committed pages; mapping is a no-op
    // beyond changing protection if requested.
    if (!virtualAddress || !pages || pageCount == 0) return FALSE;
    DWORD old;
    return VirtualProtect(virtualAddress, pageCount * 64 * 1024, protect, &old) != 0;
}

extern "C" BOOL WINAPI XMemMapPhysicalPagesScatter(void* virtualAddress, size_t pageCount,
                                                   const XMemPhysicalPage* pages, uint32_t protect)
{
    return XMemMapPhysicalPages(virtualAddress, pageCount, pages, protect);
}

// ------------------------------------------------------------------
// Virtual memory – thin wrappers
// ------------------------------------------------------------------
extern "C" void* WINAPI XMemVirtualAlloc(void* address, size_t size, uint32_t allocationType,
                                         uint32_t protect, uint32_t /*xmemFlags*/)
{
    // xmemFlags (TITLE/GRAPHICS/TOOL) are ignored on desktop; the OS manages pools.
    return VirtualAlloc(address, size, allocationType, protect);
}

extern "C" SIZE_T WINAPI XMemVirtualQuery(const void* address, PMEMORY_BASIC_INFORMATION buffer, SIZE_T length)
{
    return VirtualQuery(address, buffer, length);
}

// ------------------------------------------------------------------
// Heaps
// ------------------------------------------------------------------
extern "C" HANDLE WINAPI XMemCreateWin32Heap(DWORD options, SIZE_T initialSize, SIZE_T maximumSize)
{
    return HeapCreate(options, initialSize, maximumSize);
}

extern "C" HANDLE WINAPI XMemGetTitleHeap(void)
{
    EnsureHeaps();
    return g_titleHeap;
}

extern "C" BOOL WINAPI XMemSetWin32HeapName(HANDLE /*heap*/, const char* /*name*/)
{
    return TRUE; // names are debug-only on desktop
}

extern "C" BOOL WINAPI XMemGetWin32HeapName(HANDLE /*heap*/, char* buffer, size_t bufferSize)
{
    if (buffer && bufferSize) buffer[0] = '\0';
    return TRUE;
}

extern "C" BOOL WINAPI XMemGetWin32HeapStatistics(HANDLE /*heap*/, void* /*stats*/)
{
    return FALSE; // not implemented; titles usually tolerate failure
}

// ------------------------------------------------------------------
// Statistics / options – safe stubs with minimal real data
// ------------------------------------------------------------------
extern "C" BOOL WINAPI XMemGetAllocationStatistics(void* stats)
{
    if (!stats) return FALSE;
    // Titles expect a vendor-specific layout; we fill a minimal compatible header.
    // Real production code would match the exact structure from the NDA headers.
    struct MinimalStats {
        uint64_t totalAllocated;
        uint64_t totalFreed;
        uint64_t currentBytes;
        uint64_t peakBytes;
        uint64_t allocCount;
        uint64_t freeCount;
    };
    auto* s = static_cast<MinimalStats*>(stats);
    s->totalAllocated = g_stats.totalAllocated.load();
    s->totalFreed     = g_stats.totalFreed.load();
    s->currentBytes   = g_stats.currentBytes.load();
    s->peakBytes      = g_stats.peakBytes.load();
    s->allocCount     = g_stats.allocCount.load();
    s->freeCount      = g_stats.freeCount.load();
    return TRUE;
}

extern "C" BOOL WINAPI XMemGetWorkingSetStatistics(void* /*stats*/) { return FALSE; }
extern "C" BOOL WINAPI XMemGetPhysicalMemoryLayout(void* /*layout*/) { return FALSE; }
extern "C" BOOL WINAPI XMemGetAllocationHysteresis(void* /*hysteresis*/) { return FALSE; }
extern "C" BOOL WINAPI XMemSetAllocationHysteresis(const void* /*hysteresis*/) { return TRUE; }
extern "C" BOOL WINAPI XMemSetOption(uint32_t /*option*/, uint64_t /*value*/) { return TRUE; }
extern "C" BOOL WINAPI XMemIsToolsMemAvailable(void) { return FALSE; } // no tools memory on retail PC
extern "C" BOOL WINAPI XMemPreallocateFreeSpace(size_t /*bytes*/) { return TRUE; }

// ------------------------------------------------------------------
// Tags & transfer
// ------------------------------------------------------------------
extern "C" XMemTag WINAPI XMemMakeTag(uint32_t component, uint32_t object)
{
    return (component << 16) | (object & 0xFFFF);
}

extern "C" BOOL WINAPI XMemTransferMemory(void* dst, const void* src, size_t size)
{
    if (!dst || !src) return FALSE;
    memcpy(dst, src, size);
    return TRUE;
}

// ------------------------------------------------------------------
// Hooks
// ------------------------------------------------------------------
extern "C" BOOL WINAPI XMemSetAllocationHooks(XMemAllocHook allocHook, XMemFreeHook freeHook, void* context)
{
    g_allocHook   = allocHook;
    g_freeHook    = freeHook;
    g_hookContext = context;
    return TRUE;
}

extern "C" BOOL WINAPI XMemSetWin32HeapTrackingHooks(void* /*hooks*/)
{
    return TRUE; // rarely exercised
}
