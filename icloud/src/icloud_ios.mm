
#if defined(DM_PLATFORM_IOS)

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

#include <dmsdk/sdk.h>
#include "icloud.h"
#include <stdlib.h>
#include <string.h>



dmScript::LuaCallbackInfo* g_CloudListener = 0;
char* g_CloudQueued_result = 0;
char* g_CloudQueued_key = 0;
char* g_CloudQueued_data = 0;
char* g_CloudQueued_message = 0;

void Cloud_ResetQueued()
{
    if (g_CloudQueued_result) { free(g_CloudQueued_result); g_CloudQueued_result = 0; }
    if (g_CloudQueued_key) { free(g_CloudQueued_key); g_CloudQueued_key = 0; }
    if (g_CloudQueued_data) { free(g_CloudQueued_data); g_CloudQueued_data = 0; }
    if (g_CloudQueued_message) { free(g_CloudQueued_message); g_CloudQueued_message = 0; }
}

void Cloud_QueueCallback(const char* result, const char* key, const char* data, const char* message)
{
    if (g_CloudQueued_result != 0) {
        dmLogError("Cloud callback already queued, dropping new callback");
        return;
    }
    g_CloudQueued_result = result ? strdup(result) : strdup("ERROR");
    g_CloudQueued_key = key ? strdup(key) : strdup("");
    g_CloudQueued_data = data ? strdup(data) : strdup("");
    g_CloudQueued_message = message ? strdup(message) : strdup("");
}

// Trigger queued cloud callback into Lua. Call from main update loop (CloudUpdate).
void Cloud_TriggerCallback()
{
    if (!g_CloudQueued_result) return;
    if (!g_CloudListener) {
        Cloud_ResetQueued();
        return;
    }

    lua_State* L = dmScript::GetCallbackLuaContext(g_CloudListener);
    DM_LUA_STACK_CHECK(L, 0);

    if (dmScript::SetupCallback(g_CloudListener))
    {
        lua_createtable(L, 0, 4);

        lua_pushstring(L, "result");
        lua_pushstring(L, g_CloudQueued_result ? g_CloudQueued_result : "ERROR");
        lua_settable(L, -3);

        lua_pushstring(L, "key");
        lua_pushstring(L, g_CloudQueued_key ? g_CloudQueued_key : "");
        lua_settable(L, -3);

        lua_pushstring(L, "data");
        lua_pushstring(L, g_CloudQueued_data ? g_CloudQueued_data : "");
        lua_settable(L, -3);

        lua_pushstring(L, "message");
        lua_pushstring(L, g_CloudQueued_message ? g_CloudQueued_message : "");
        lua_settable(L, -3);

        if (lua_pcall(L, 2, 0, 0) != 0)
        {
            dmLogError("Error running cloud callback: %s", lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        dmScript::TeardownCallback(g_CloudListener);
        // keep listener persistent; do NOT destroy it here; dmScript::TeardownCallback expects the callback to remain.
    }

    Cloud_ResetQueued();
}

// iCloud Key-Value (NSUbiquitousKeyValueStore) helpers

bool Cloud_IsSupportedImpl()
{
    NSUbiquitousKeyValueStore* store = [NSUbiquitousKeyValueStore defaultStore];
    return store != nil;
}

bool Cloud_SetListenerImpl(lua_State* L, int index)
{
    if (g_CloudListener) {
        dmScript::DestroyCallback(g_CloudListener);
        g_CloudListener = 0;
    }
    g_CloudListener = dmScript::CreateCallback(L, index);
    return g_CloudListener != 0;
}

static void PostResultToQueue(NSString* result, NSString* key, NSString* data, NSString* message)
{
    Cloud_QueueCallback([result UTF8String], [key UTF8String], [data UTF8String], [message UTF8String]);
}

// Save binary data (bytes) to iCloud Key-Value store, encoding as base64 string
bool Cloud_SaveImpl(const char* key, const void* data, size_t data_len, lua_State* L, int callback_index)
{
    if (!key) return false;
    NSString* nkey = [NSString stringWithUTF8String:key];
    NSData* blob = nil;
    if (data && data_len > 0) {
        blob = [NSData dataWithBytes:data length:data_len];
    } else {
        blob = [NSData data];
    }
    if (!blob) {
        PostResultToQueue(@"ERROR", nkey, @"", @"Failed to convert data to NSData");
        return false;
    }

    NSUbiquitousKeyValueStore* store = [NSUbiquitousKeyValueStore defaultStore];
    if (!store) {
        PostResultToQueue(@"ERROR", nkey, @"", @"iCloud Key-Value store not available");
        return false;
    }

    NSString* base64 = [blob base64EncodedStringWithOptions:0];
    [store setObject:base64 forKey:nkey];
    BOOL didSync = [store synchronize];

    // For binary data, return the base64 string as 'data' in the callback
    if (didSync) {
        PostResultToQueue(@"SUCCESS", nkey, base64, @"");
    } else {
        PostResultToQueue(@"SUCCESS", nkey, base64, @"sync_pending");
    }
    return true;
}

// Load binary data (bytes) from iCloud Key-Value store, returning as base64 string in callback
bool Cloud_LoadImpl(const char* key, lua_State* L, int callback_index)
{
    if (!key) return false;
    NSString* nkey = [NSString stringWithUTF8String:key];
    NSUbiquitousKeyValueStore* store = [NSUbiquitousKeyValueStore defaultStore];
    if (!store) {
        PostResultToQueue(@"ERROR", nkey, @"", @"iCloud Key-Value store not available");
        return false;
    }

    id obj = [store objectForKey:nkey];
    if (!obj) {
        PostResultToQueue(@"ERROR", nkey, @"", @"not_found");
        return true;
    }

    NSString* base64 = nil;
    if ([obj isKindOfClass:[NSString class]]) {
        base64 = (NSString*)obj;
    } else {
        PostResultToQueue(@"ERROR", nkey, @"", @"unsupported_value_type");
        return true;
    }

    // Decode base64 and print length and hex dump of first and last 16 bytes
    NSData* decoded = [[NSData alloc] initWithBase64EncodedString:base64 options:0];
    if (!decoded) {
        dmLogInfo("[Cloud_LoadImpl] key=%s, base64 decode failed", key);
        PostResultToQueue(@"ERROR", nkey, @"", @"base64_decode_failed");
        return true;
    }

    // Return the binary data as base64 string in the callback (string-safe)
    NSString* reencodedBase64 = [decoded base64EncodedStringWithOptions:0];
    PostResultToQueue(@"SUCCESS", nkey, reencodedBase64, @"");
    return true;
}

bool Cloud_DeleteImpl(const char* key, lua_State* L, int callback_index)
{
    if (!key) return false;
    NSString* nkey = [NSString stringWithUTF8String:key];
    NSUbiquitousKeyValueStore* store = [NSUbiquitousKeyValueStore defaultStore];
    if (!store) {
        PostResultToQueue(@"ERROR", nkey, @"", @"iCloud Key-Value store not available");
        return false;
    }

    [store removeObjectForKey:nkey];
    BOOL didSync = [store synchronize];
    if (didSync) {
        PostResultToQueue(@"SUCCESS", nkey, @"", @"");
    } else {
        PostResultToQueue(@"SUCCESS", nkey, @"", @"sync_pending");
    }
    return true;
}

bool Cloud_SyncImpl(lua_State* L, int callback_index)
{
    NSUbiquitousKeyValueStore* store = [NSUbiquitousKeyValueStore defaultStore];
    if (!store) {
        PostResultToQueue(@"ERROR", @"", @"", @"iCloud Key-Value store not available");
        return false;
    }
    BOOL didSync = [store synchronize];
    if (didSync) {
        PostResultToQueue(@"SUCCESS", @"", @"", @"sync_ok");
    } else {
        PostResultToQueue(@"SUCCESS", @"", @"", @"sync_pending");
    }
    return true;
}

// Observes external changes and queues "CHANGE" events
// Cloud_ExternalChange: queue change event with base64 string for binary data
static void Cloud_ExternalChange(NSNotification* notification)
{
    NSDictionary* userInfo = [notification userInfo];
    NSArray* keys = [userInfo objectForKey:NSUbiquitousKeyValueStoreChangedKeysKey];
    for (NSString* k in keys) {
        id value = [[NSUbiquitousKeyValueStore defaultStore] objectForKey:k];
        NSString* valueStr = @"";
        if ([value isKindOfClass:[NSString class]]) valueStr = (NSString*)value;
        // For binary data, just pass the base64 string
        Cloud_QueueCallback("CHANGE", [k UTF8String], [valueStr UTF8String], "");
    }
}

__attribute__((constructor))
static void Cloud_Init()
{
    [[NSNotificationCenter defaultCenter] addObserverForName:NSUbiquitousKeyValueStoreDidChangeExternallyNotification
                                                      object:[NSUbiquitousKeyValueStore defaultStore]
                                                       queue:[NSOperationQueue mainQueue]
                                                  usingBlock:^(NSNotification* note){
        Cloud_ExternalChange(note);
    }];
}


#endif