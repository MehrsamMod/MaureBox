#define XGAMERUNTIME_EXPORTS
#include "xgameruntime.h"

#include <atomic>
#include <mutex>
#include <string>
#include <queue>
#include <thread>
#include <condition_variable>
#include <filesystem>
#include <shlobj.h>

namespace fs = std::filesystem;

//#define XGR_LOG   // uncomment for OutputDebugString logging

#ifdef XGR_LOG
#define LOG(fmt, ...) do { char b[512]; sprintf_s(b, "[xgameruntime] " fmt "\n", ##__VA_ARGS__); OutputDebugStringA(b); } while(0)
#else
#define LOG(...)
#endif

// ============================================================
// Global state
// ============================================================
static std::atomic<bool> g_initialized{false};
static XTaskQueueHandle  g_processQueue = nullptr;

static constexpr XUserId      FAKE_USER_ID  = 0x4D41555200000001ULL; // "MAUR"...
static constexpr XUserLocalId FAKE_LOCAL_ID = 1;
static constexpr const char*  FAKE_GAMERTAG = "MaureboxPlayer";

// ============================================================
// Minimal Task Queue
// ============================================================
struct TaskQueue {
    std::mutex mtx;
    std::condition_variable cv;
    std::queue<std::pair<XTaskQueueCallback, void*>> jobs;
    std::atomic<int> refCount{1};
    std::atomic<bool> terminated{false};
};

static void WorkerThread(TaskQueue* q) {
    while (true) {
        XTaskQueueCallback cb = nullptr;
        void* ctx = nullptr;

        {
            std::unique_lock lock(q->mtx);
            q->cv.wait(lock, [&] {
                return !q->jobs.empty() || q->terminated.load();
            });

            if (q->terminated && q->jobs.empty())
                break;

            if (!q->jobs.empty()) {
                auto [c, x] = q->jobs.front();
                q->jobs.pop();
                cb = c;
                ctx = x;
            }
        }

        if (cb)
            cb(ctx, false);
    }
}

// ============================================================
// Helpers
// ============================================================
static std::string GetStorageRoot(const char* subfolder = nullptr) {
    char path[MAX_PATH]{};
    SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path);
    std::string root = std::string(path) + "\\Maurebox";
    if (subfolder) {
        root += "\\";
        root += subfolder;
    }
    std::error_code ec;
    fs::create_directories(root, ec);
    return root;
}

// ============================================================
// Core
// ============================================================
XGR_API HRESULT XGameRuntimeInitialize() {
    bool expected = false;
    if (g_initialized.compare_exchange_strong(expected, true)) {
        LOG("XGameRuntimeInitialize");
        XTaskQueueCreate(0, 0, &g_processQueue);
    }
    return S_OK;
}

XGR_API HRESULT XGameRuntimeInitializeWithOptions(const void*) {
    return XGameRuntimeInitialize();
}

XGR_API void XGameRuntimeUninitialize() {
    if (g_initialized.exchange(false)) {
        LOG("XGameRuntimeUninitialize");
        if (g_processQueue) {
            XTaskQueueCloseHandle(g_processQueue);
            g_processQueue = nullptr;
        }
    }
}

XGR_API bool XGameRuntimeIsFeatureAvailable(uint32_t) {
    return true;
}

// ============================================================
// Task Queue
// ============================================================
XGR_API HRESULT XTaskQueueCreate(uint32_t, uint32_t, XTaskQueueHandle* out) {
    if (!out) return E_INVALIDARG;
    auto* q = new TaskQueue();
    std::thread(WorkerThread, q).detach();
    *out = q;
    LOG("XTaskQueueCreate -> %p", q);
    return S_OK;
}

XGR_API HRESULT XTaskQueueSubmitCallback(XTaskQueueHandle queue, XTaskQueuePort, void* context, XTaskQueueCallback callback) {
    if (!queue || !callback) return E_INVALIDARG;
    auto* q = static_cast<TaskQueue*>(queue);
    {
        std::lock_guard lock(q->mtx);
        if (q->terminated) return E_ABORT;
        q->jobs.emplace(callback, context);
    }
    q->cv.notify_one();
    return S_OK;
}

XGR_API HRESULT XTaskQueueSubmitDelayedCallback(XTaskQueueHandle queue, XTaskQueuePort port,
                                                 uint32_t delayMs, void* context, XTaskQueueCallback callback) {
    std::thread([=]() {
        Sleep(delayMs);
        XTaskQueueSubmitCallback(queue, port, context, callback);
    }).detach();
    return S_OK;
}

XGR_API HRESULT XTaskQueueDispatch(XTaskQueueHandle, XTaskQueuePort, uint32_t timeoutMs) {
    if (timeoutMs > 0)
        Sleep(min(timeoutMs, 16u));
    return S_OK;
}

XGR_API void XTaskQueueTerminate(XTaskQueueHandle queue, bool, void* context, XTaskQueueCallback callback) {
    if (!queue) return;
    auto* q = static_cast<TaskQueue*>(queue);
    q->terminated = true;
    q->cv.notify_all();
    if (callback) callback(context, false);
}

XGR_API void XTaskQueueCloseHandle(XTaskQueueHandle queue) {
    if (!queue) return;
    auto* q = static_cast<TaskQueue*>(queue);
    if (q->refCount.fetch_sub(1) == 1) {
        XTaskQueueTerminate(queue, true, nullptr, nullptr);
        delete q;
        LOG("XTaskQueueCloseHandle deleted %p", q);
    }
}

XGR_API HRESULT XTaskQueueDuplicateHandle(XTaskQueueHandle queue, XTaskQueueHandle* out) {
    if (!queue || !out) return E_INVALIDARG;
    static_cast<TaskQueue*>(queue)->refCount.fetch_add(1);
    *out = queue;
    return S_OK;
}

XGR_API void XTaskQueueSetCurrentProcessTaskQueue(XTaskQueueHandle queue) {
    g_processQueue = queue;
}

XGR_API XTaskQueueHandle XTaskQueueGetCurrentProcessTaskQueue() {
    return g_processQueue;
}

XGR_API HRESULT XTaskQueueRegisterWaiter(XTaskQueueHandle, XTaskQueuePort, HANDLE, void*, XTaskQueueCallback) { return S_OK; }
XGR_API void    XTaskQueueUnregisterWaiter(XTaskQueueHandle, XTaskQueuePort, uint64_t) {}
XGR_API HRESULT XTaskQueueRegisterMonitor(XTaskQueueHandle, void*, XTaskQueueMonitorCallback, uint64_t* token) {
    if (token) *token = 1;
    return S_OK;
}
XGR_API void    XTaskQueueUnregisterMonitor(XTaskQueueHandle, uint64_t) {}
XGR_API HRESULT XTaskQueueGetPort(XTaskQueueHandle, XTaskQueuePort, void**) { return E_NOTIMPL; }
XGR_API HRESULT XTaskQueueCreateComposite(XTaskQueueHandle, XTaskQueueHandle, XTaskQueueHandle* out) {
    return XTaskQueueCreate(0, 0, out);
}

// ============================================================
// Async
// ============================================================
XGR_API HRESULT XAsyncGetStatus(XAsyncBlock*, bool) { return S_OK; }
XGR_API HRESULT XAsyncCancel(XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XAsyncRun(XAsyncBlock*, void*) { return S_OK; }
XGR_API HRESULT XAsyncGetResultSize(XAsyncBlock*, size_t* size) {
    if (size) *size = 0;
    return S_OK;
}

// ============================================================
// User
// ============================================================
XGR_API HRESULT XUserAddAsync(XUserAddOptions, XAsyncBlock*) { return S_OK; }

XGR_API HRESULT XUserAddResult(XAsyncBlock*, XUserHandle* user) {
    if (!user) return E_INVALIDARG;
    *user = reinterpret_cast<XUserHandle>(FAKE_USER_ID);
    return S_OK;
}

XGR_API HRESULT XUserGetId(XUserHandle, XUserId* id) {
    if (!id) return E_INVALIDARG;
    *id = FAKE_USER_ID;
    return S_OK;
}

XGR_API void XUserCloseHandle(XUserHandle) {}

XGR_API HRESULT XUserGetGamertag(XUserHandle, size_t bufferSize, char* buffer, size_t* required) {
    const size_t len = strlen(FAKE_GAMERTAG) + 1;
    if (required) *required = len;
    if (bufferSize < len) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    strcpy_s(buffer, bufferSize, FAKE_GAMERTAG);
    return S_OK;
}

XGR_API HRESULT XUserGetLocalId(XUserHandle, XUserLocalId* id) {
    if (!id) return E_INVALIDARG;
    *id = FAKE_LOCAL_ID;
    return S_OK;
}

XGR_API HRESULT XUserGetIsGuest(XUserHandle, bool* isGuest) {
    if (isGuest) *isGuest = false;
    return S_OK;
}

XGR_API HRESULT XUserGetState(XUserHandle, uint32_t* state) {
    if (state) *state = 0; // SignedIn
    return S_OK;
}

XGR_API HRESULT XUserFindUserById(XUserId, XUserHandle* user) {
    return XUserAddResult(nullptr, user);
}

XGR_API HRESULT XUserFindUserByLocalId(XUserLocalId, XUserHandle* user) {
    return XUserAddResult(nullptr, user);
}

XGR_API HRESULT XUserGetMaxUsers(uint32_t* maxUsers) {
    if (maxUsers) *maxUsers = 1;
    return S_OK;
}

XGR_API int32_t XUserCompare(XUserHandle a, XUserHandle b) {
    return (a == b) ? 0 : 1;
}

XGR_API HRESULT XUserDuplicateHandle(XUserHandle user, XUserHandle* out) {
    if (out) *out = user;
    return S_OK;
}

XGR_API HRESULT XUserIsStoreUser(XUserHandle, bool* v) { if (v) *v = false; return S_OK; }
XGR_API HRESULT XUserIsSignOutPresent(bool* present) { if (present) *present = false; return S_OK; }
XGR_API HRESULT XUserGetAgeGroup(XUserHandle, uint32_t* age) { if (age) *age = 3; return S_OK; } // Adult
XGR_API HRESULT XUserCheckPrivilege(XUserHandle, uint32_t, bool* has) { if (has) *has = true; return S_OK; }
XGR_API HRESULT XUserRegisterForChangeEvent(XTaskQueueHandle, void*, void*, uint64_t* token) {
    if (token) *token = 1;
    return S_OK;
}
XGR_API void XUserUnregisterForChangeEvent(uint64_t) {}
XGR_API HRESULT XUserSignOutAsync(XUserHandle, XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XUserSignOutResult(XAsyncBlock*) { return S_OK; }

// ============================================================
// System
// ============================================================
XGR_API HRESULT XSystemGetDeviceType(XSystemDeviceType* type) {
    if (!type) return E_INVALIDARG;
    *type = XSystemDeviceType::Pc;
    return S_OK;
}

XGR_API HRESULT XGameGetXboxTitleId(uint32_t* titleId) {
    if (!titleId) return E_INVALIDARG;
    *titleId = 0x4D415552; // "MAUR"
    return S_OK;
}

XGR_API HRESULT XSystemGetAnalyticsInfo(void*, size_t) { return S_OK; }
XGR_API HRESULT XSystemGetRuntimeInfo(void*, size_t) { return S_OK; }

// ============================================================
// Storage
// ============================================================
XGR_API HRESULT XPersistentLocalStorageGetPathSize(size_t* size) {
    auto p = GetStorageRoot("PLS");
    if (size) *size = p.size() + 1;
    return S_OK;
}

XGR_API HRESULT XPersistentLocalStorageGetPath(size_t bufferSize, char* buffer, size_t* required) {
    auto p = GetStorageRoot("PLS");
    if (required) *required = p.size() + 1;
    if (bufferSize < p.size() + 1) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    strcpy_s(buffer, bufferSize, p.c_str());
    return S_OK;
}

XGR_API HRESULT XPersistentLocalStorageGetSpaceInfo(uint64_t* freeBytes, uint64_t* totalBytes) {
    if (freeBytes)  *freeBytes  = 64ull << 30;  // 64 GB
    if (totalBytes) *totalBytes = 512ull << 30;
    return S_OK;
}

XGR_API HRESULT XPackageGetCurrentProcessPackageIdentifier(size_t bufferSize, char* buffer, size_t* required) {
    const char* id = "MaureboxPackage";
    size_t len = strlen(id) + 1;
    if (required) *required = len;
    if (bufferSize < len) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    strcpy_s(buffer, bufferSize, id);
    return S_OK;
}

XGR_API bool XPackageIsPackagedProcess() { return true; }

XGR_API HRESULT XPackageMount(const char*, XPackageMountHandle* mount) {
    if (mount) *mount = reinterpret_cast<XPackageMountHandle>(1);
    return S_OK;
}

XGR_API void XPackageCloseMountHandle(XPackageMountHandle) {}

XGR_API HRESULT XPackageGetMountPathSize(XPackageMountHandle, size_t* size) {
    auto p = GetStorageRoot("Mount");
    if (size) *size = p.size() + 1;
    return S_OK;
}

XGR_API HRESULT XPackageGetMountPath(XPackageMountHandle, size_t bufferSize, char* buffer, size_t* required) {
    auto p = GetStorageRoot("Mount");
    if (required) *required = p.size() + 1;
    if (bufferSize < p.size() + 1) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    strcpy_s(buffer, bufferSize, p.c_str());
    return S_OK;
}

XGR_API HRESULT XPackageMountWithUiAsync(const char*, XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XPackageMountWithUiResult(XAsyncBlock*, XPackageMountHandle* mount) {
    return XPackageMount(nullptr, mount);
}

XGR_API HRESULT XGameSaveFilesGetFolderWithUiAsync(XUserHandle, const char*, XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XGameSaveFilesGetFolderWithUiResult(XAsyncBlock*, size_t bufferSize, char* buffer, size_t* required) {
    auto p = GetStorageRoot("GameSave");
    if (required) *required = p.size() + 1;
    if (bufferSize < p.size() + 1) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    strcpy_s(buffer, bufferSize, p.c_str());
    return S_OK;
}

XGR_API HRESULT XGameSaveFilesGetRemainingQuota(XUserHandle, const char*, int64_t* remaining) {
    if (remaining) *remaining = 1ll << 30; // 1 GB
    return S_OK;
}

// ============================================================
// Store + UI + Misc (stubs)
// ============================================================
XGR_API HRESULT XStoreQueryProductForCurrentGameAsync(XAsyncBlock*) { return S_OK; }

XGR_API HRESULT XGameUiSetUiCallbacks(const void*) { return S_OK; }
XGR_API HRESULT XGameUiSetNotificationPositionHint(uint32_t) { return S_OK; }
XGR_API HRESULT XGameUiShowErrorDialogAsync(HRESULT, const char*, XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XGameUiShowErrorDialogResult(XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XGameUiShowMessageDialogAsync(const char*, const char*, const char*, const char*, const char*, XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XGameUiShowMessageDialogResult(XAsyncBlock*, uint32_t* result) {
    if (result) *result = 0;
    return S_OK;
}
XGR_API HRESULT XGameUiShowTextEntryAsync(const char*, const char*, const char*, uint32_t, XAsyncBlock*) { return S_OK; }
XGR_API HRESULT XGameUiShowTextEntryResultSize(XAsyncBlock*, size_t* size) { if (size) *size = 1; return S_OK; }
XGR_API HRESULT XGameUiShowTextEntryResult(XAsyncBlock*, size_t bufferSize, char* buffer, size_t*) {
    if (buffer && bufferSize) buffer[0] = '\0';
    return S_OK;
}
XGR_API HRESULT XGameUiShowWebAuthenticationAsync(const char*, const char*, XAsyncBlock*) { return E_NOTIMPL; }
XGR_API HRESULT XGameUiShowWebAuthenticationWithOptionsAsync(const void*, XAsyncBlock*) { return E_NOTIMPL; }
XGR_API HRESULT XGameUiShowWebAuthenticationResultSize(XAsyncBlock*, size_t* size) { if (size) *size = 0; return S_OK; }
XGR_API HRESULT XGameUiShowWebAuthenticationResult(XAsyncBlock*, size_t, char*, size_t*) { return E_NOTIMPL; }

XGR_API void XGameUiSetMessageDialogUiResponse(uint32_t) {}
XGR_API void XGameUiSetPlayerPickerUiResponse(const void*) {}
XGR_API void XGameUiSetTextEntryUiResponse(const char*) {}
XGR_API void XGameUiSetPlayerProfileCardUiResponse() {}
XGR_API void XGameUiSetSendGameInviteUiResponse() {}
XGR_API void XGameUiSetAchievementsUiResponse() {}
XGR_API void XGameUiSetMultiplayerActivityGameInviteUiResponse() {}
XGR_API void XGameUiSetErrorDialogUiResponse() {}

XGR_API HRESULT XDisplayTryEnableHdrMode(uint32_t, void*) { return S_OK; }
XGR_API HRESULT XGameStreamingGetConnectionState(uint32_t* state) {
    if (state) *state = 0;
    return S_OK;
}
XGR_API HRESULT XGameActivationRegisterForEvent(void*, void*, uint64_t* token) {
    if (token) *token = 1;
    return S_OK;
}
XGR_API void XGameActivationUnregisterForEvent(uint64_t) {}

// ============================================================
// DllMain
// ============================================================
BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
    } else if (reason == DLL_PROCESS_DETACH) {
        XGameRuntimeUninitialize();
    }
    return TRUE;
}
