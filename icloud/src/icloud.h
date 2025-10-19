#pragma once
#if defined(DM_PLATFORM_IOS)

#include <dmsdk/sdk.h>




// iCloud Key-Value (NSUbiquitousKeyValueStore) helpers exposed for the extension



// Returns whether iCloud KV store is available on this device
bool Cloud_IsSupportedImpl();

// Set a Lua listener (callback) that will receive asynchronous cloud events.
// The Lua callback is created with dmScript::CreateCallback from the provided lua_State and index.
bool Cloud_SetListenerImpl(lua_State* L, int index);

// Save UTF-8 data (usually JSON or base64) to iCloud under key.
// The provided lua_State and callback_index can be used to create an immediate callback context if desired.
// Save binary data (bytes) to iCloud under key. Data is passed as pointer and length.
bool Cloud_SaveImpl(const char* key, const void* data, size_t data_len, lua_State* L, int callback_index);

// Load data for key from iCloud. Result will be queued and delivered to the listener or callback.
bool Cloud_LoadImpl(const char* key, lua_State* L, int callback_index);

// Delete the key from iCloud.
bool Cloud_DeleteImpl(const char* key, lua_State* L, int callback_index);

// Force a synchronize of the iCloud key-value store.
bool Cloud_SyncImpl(lua_State* L, int callback_index);

// Internal: queue a single callback/result to be triggered on the main thread/update loop.
// result is e.g. "SUCCESS"|"ERROR"|"CHANGE", key is the affected key, data is UTF-8 payload, message is optional error/text.
void Cloud_QueueCallback(const char* result, const char* key, const char* data, const char* message);

// Internal: trigger the queued cloud callback (call from CloudUpdate to dispatch into Lua)
void Cloud_TriggerCallback();

// Shared dependencies for cloud.cpp and cloud_ios.mm
void Cloud_ResetQueued();
extern dmScript::LuaCallbackInfo* g_CloudListener;
extern char* g_CloudQueued_result;
extern char* g_CloudQueued_key;
extern char* g_CloudQueued_data;
extern char* g_CloudQueued_message;
extern size_t g_CloudQueued_data_len;

#endif // DM_PLATFORM_IOS