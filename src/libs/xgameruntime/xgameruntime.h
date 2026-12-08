#pragma once

#include <windows.h>
#include <stdint.h>

#ifdef XGAMERUNTIME_EXPORTS
#define XGR_API __declspec(dllexport)
#else
#define XGR_API __declspec(dllimport)
#endif

// Core types
typedef uint64_t XUserId;
typedef uint64_t XUserLocalId;
typedef void*    XTaskQueueHandle;
typedef void*    XUserHandle;
typedef void*    XAsyncBlock;
typedef void*    XPackageMountHandle;
typedef uint32_t XTaskQueuePort;

enum class XSystemDeviceType : uint32_t {
    Unknown      = 0,
    XboxOne      = 1,
    XboxOneS     = 2,
    XboxOneX     = 3,
    XboxSeriesS  = 4,
    XboxSeriesX  = 5,
    Pc           = 6
};

enum class XUserAddOptions : uint32_t {
    None                     = 0,
    AddDefaultUserSilently   = 1,
    AllowGuests              = 2
};

using XTaskQueueCallback        = void (CALLBACK*)(void* context, bool canceled);
using XTaskQueueMonitorCallback = void (CALLBACK*)(void* context, XTaskQueueHandle queue, XTaskQueuePort port);

// ============================================================
// Core
// ============================================================
XGR_API HRESULT XGameRuntimeInitialize();
XGR_API HRESULT XGameRuntimeInitializeWithOptions(const void* options);
XGR_API void    XGameRuntimeUninitialize();
XGR_API bool    XGameRuntimeIsFeatureAvailable(uint32_t featureId);

// ============================================================
// Task Queue
// ============================================================
XGR_API HRESULT XTaskQueueCreate(uint32_t workMode, uint32_t completionMode, XTaskQueueHandle* queue);
XGR_API HRESULT XTaskQueueSubmitCallback(XTaskQueueHandle queue, XTaskQueuePort port, void* context, XTaskQueueCallback callback);
XGR_API HRESULT XTaskQueueSubmitDelayedCallback(XTaskQueueHandle queue, XTaskQueuePort port, uint32_t delayMs, void* context, XTaskQueueCallback callback);
XGR_API HRESULT XTaskQueueDispatch(XTaskQueueHandle queue, XTaskQueuePort port, uint32_t timeoutMs);
XGR_API void    XTaskQueueTerminate(XTaskQueueHandle queue, bool wait, void* context, XTaskQueueCallback callback);
XGR_API void    XTaskQueueCloseHandle(XTaskQueueHandle queue);
XGR_API HRESULT XTaskQueueDuplicateHandle(XTaskQueueHandle queue, XTaskQueueHandle* duplicated);
XGR_API HRESULT XTaskQueueRegisterWaiter(XTaskQueueHandle queue, XTaskQueuePort port, HANDLE waitHandle, void* context, XTaskQueueCallback callback);
XGR_API void    XTaskQueueUnregisterWaiter(XTaskQueueHandle queue, XTaskQueuePort port, uint64_t token);
XGR_API HRESULT XTaskQueueRegisterMonitor(XTaskQueueHandle queue, void* context, XTaskQueueMonitorCallback callback, uint64_t* token);
XGR_API void    XTaskQueueUnregisterMonitor(XTaskQueueHandle queue, uint64_t token);
XGR_API void    XTaskQueueSetCurrentProcessTaskQueue(XTaskQueueHandle queue);
XGR_API XTaskQueueHandle XTaskQueueGetCurrentProcessTaskQueue();
XGR_API HRESULT XTaskQueueGetPort(XTaskQueueHandle queue, XTaskQueuePort port, void** portHandle);
XGR_API HRESULT XTaskQueueCreateComposite(XTaskQueueHandle workSource, XTaskQueueHandle completionSource, XTaskQueueHandle* queue);

// ============================================================
// Async
// ============================================================
XGR_API HRESULT XAsyncGetStatus(XAsyncBlock* async, bool wait);
XGR_API HRESULT XAsyncCancel(XAsyncBlock* async);
XGR_API HRESULT XAsyncRun(XAsyncBlock* async, void* context);
XGR_API HRESULT XAsyncGetResultSize(XAsyncBlock* async, size_t* size);

// ============================================================
// User
// ============================================================
XGR_API HRESULT XUserAddAsync(XUserAddOptions options, XAsyncBlock* async);
XGR_API HRESULT XUserAddResult(XAsyncBlock* async, XUserHandle* user);
XGR_API HRESULT XUserGetId(XUserHandle user, XUserId* userId);
XGR_API void    XUserCloseHandle(XUserHandle user);
XGR_API HRESULT XUserGetGamertag(XUserHandle user, size_t bufferSize, char* buffer, size_t* required);
XGR_API HRESULT XUserGetLocalId(XUserHandle user, XUserLocalId* localId);
XGR_API HRESULT XUserGetIsGuest(XUserHandle user, bool* isGuest);
XGR_API HRESULT XUserGetState(XUserHandle user, uint32_t* state);
XGR_API HRESULT XUserFindUserById(XUserId userId, XUserHandle* user);
XGR_API HRESULT XUserFindUserByLocalId(XUserLocalId localId, XUserHandle* user);
XGR_API HRESULT XUserGetMaxUsers(uint32_t* maxUsers);
XGR_API int32_t XUserCompare(XUserHandle user1, XUserHandle user2);
XGR_API HRESULT XUserDuplicateHandle(XUserHandle user, XUserHandle* duplicated);
XGR_API HRESULT XUserIsStoreUser(XUserHandle user, bool* isStoreUser);
XGR_API HRESULT XUserIsSignOutPresent(bool* isSignOutPresent);
XGR_API HRESULT XUserGetAgeGroup(XUserHandle user, uint32_t* ageGroup);
XGR_API HRESULT XUserCheckPrivilege(XUserHandle user, uint32_t privilege, bool* hasPrivilege);
XGR_API HRESULT XUserRegisterForChangeEvent(XTaskQueueHandle queue, void* context, void* callback, uint64_t* token);
XGR_API void    XUserUnregisterForChangeEvent(uint64_t token);
XGR_API HRESULT XUserSignOutAsync(XUserHandle user, XAsyncBlock* async);
XGR_API HRESULT XUserSignOutResult(XAsyncBlock* async);

// ============================================================
// System
// ============================================================
XGR_API HRESULT XSystemGetDeviceType(XSystemDeviceType* deviceType);
XGR_API HRESULT XGameGetXboxTitleId(uint32_t* titleId);
XGR_API HRESULT XSystemGetAnalyticsInfo(void* info, size_t infoSize);
XGR_API HRESULT XSystemGetRuntimeInfo(void* info, size_t infoSize);

// ============================================================
// Storage / Package / GameSave
// ============================================================
XGR_API HRESULT XPersistentLocalStorageGetPathSize(size_t* pathSize);
XGR_API HRESULT XPersistentLocalStorageGetPath(size_t bufferSize, char* buffer, size_t* required);
XGR_API HRESULT XPersistentLocalStorageGetSpaceInfo(uint64_t* freeBytes, uint64_t* totalBytes);

XGR_API HRESULT XPackageGetCurrentProcessPackageIdentifier(size_t bufferSize, char* buffer, size_t* required);
XGR_API bool    XPackageIsPackagedProcess();
XGR_API HRESULT XPackageMount(const char* packageIdentifier, XPackageMountHandle* mount);
XGR_API void    XPackageCloseMountHandle(XPackageMountHandle mount);
XGR_API HRESULT XPackageGetMountPathSize(XPackageMountHandle mount, size_t* pathSize);
XGR_API HRESULT XPackageGetMountPath(XPackageMountHandle mount, size_t bufferSize, char* buffer, size_t* required);
XGR_API HRESULT XPackageMountWithUiAsync(const char* packageIdentifier, XAsyncBlock* async);
XGR_API HRESULT XPackageMountWithUiResult(XAsyncBlock* async, XPackageMountHandle* mount);

XGR_API HRESULT XGameSaveFilesGetFolderWithUiAsync(XUserHandle user, const char* configurationId, XAsyncBlock* async);
XGR_API HRESULT XGameSaveFilesGetFolderWithUiResult(XAsyncBlock* async, size_t bufferSize, char* buffer, size_t* required);
XGR_API HRESULT XGameSaveFilesGetRemainingQuota(XUserHandle user, const char* configurationId, int64_t* remainingQuota);

// ============================================================
// Store
// ============================================================
XGR_API HRESULT XStoreQueryProductForCurrentGameAsync(XAsyncBlock* async);

// ============================================================
// UI
// ============================================================
XGR_API HRESULT XGameUiSetUiCallbacks(const void* callbacks);
XGR_API HRESULT XGameUiSetNotificationPositionHint(uint32_t position);
XGR_API HRESULT XGameUiShowErrorDialogAsync(HRESULT errorCode, const char* context, XAsyncBlock* async);
XGR_API HRESULT XGameUiShowErrorDialogResult(XAsyncBlock* async);
XGR_API HRESULT XGameUiShowMessageDialogAsync(const char* titleText, const char* contentText,
                                               const char* button1, const char* button2, const char* button3,
                                               XAsyncBlock* async);
XGR_API HRESULT XGameUiShowMessageDialogResult(XAsyncBlock* async, uint32_t* result);
XGR_API HRESULT XGameUiShowTextEntryAsync(const char* titleText, const char* descriptionText,
                                           const char* defaultText, uint32_t maxLength, XAsyncBlock* async);
XGR_API HRESULT XGameUiShowTextEntryResultSize(XAsyncBlock* async, size_t* resultSize);
XGR_API HRESULT XGameUiShowTextEntryResult(XAsyncBlock* async, size_t bufferSize, char* buffer, size_t* required);
XGR_API HRESULT XGameUiShowWebAuthenticationAsync(const char* startUrl, const char* endUrl, XAsyncBlock* async);
XGR_API HRESULT XGameUiShowWebAuthenticationWithOptionsAsync(const void* options, XAsyncBlock* async);
XGR_API HRESULT XGameUiShowWebAuthenticationResultSize(XAsyncBlock* async, size_t* resultSize);
XGR_API HRESULT XGameUiShowWebAuthenticationResult(XAsyncBlock* async, size_t bufferSize, char* buffer, size_t* required);

XGR_API void XGameUiSetMessageDialogUiResponse(uint32_t response);
XGR_API void XGameUiSetPlayerPickerUiResponse(const void* response);
XGR_API void XGameUiSetTextEntryUiResponse(const char* text);
XGR_API void XGameUiSetPlayerProfileCardUiResponse();
XGR_API void XGameUiSetSendGameInviteUiResponse();
XGR_API void XGameUiSetAchievementsUiResponse();
XGR_API void XGameUiSetMultiplayerActivityGameInviteUiResponse();
XGR_API void XGameUiSetErrorDialogUiResponse();

// ============================================================
// Misc
// ============================================================
XGR_API HRESULT XDisplayTryEnableHdrMode(uint32_t mode, void* result);
XGR_API HRESULT XGameStreamingGetConnectionState(uint32_t* state);
XGR_API HRESULT XGameActivationRegisterForEvent(void* context, void* callback, uint64_t* token);
XGR_API void    XGameActivationUnregisterForEvent(uint64_t token);
