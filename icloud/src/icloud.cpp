#if defined(DM_PLATFORM_IOS)

#include "icloud.h"
#include <dmsdk/sdk.h>

void Cloud_TriggerCallback()
{
    if (g_CloudQueued_result)
    {
        if (!g_CloudListener)
        {
            Cloud_ResetQueued();
        }
        else
        {
            lua_State* Lc = dmScript::GetCallbackLuaContext(g_CloudListener);
            DM_LUA_STACK_CHECK(Lc, 0);

            if (dmScript::SetupCallback(g_CloudListener))
            {
                lua_createtable(Lc, 0, 4);

                lua_pushstring(Lc, "result");
                lua_pushstring(Lc, g_CloudQueued_result ? g_CloudQueued_result : "ERROR");
                lua_settable(Lc, -3);

                lua_pushstring(Lc, "key");
                lua_pushstring(Lc, g_CloudQueued_key ? g_CloudQueued_key : "");
                lua_settable(Lc, -3);

                lua_pushstring(Lc, "data");

                // Minimal base64 decoder
                if (g_CloudQueued_data && g_CloudQueued_data[0]) {
                    static const unsigned char b64_table[256] = {
                        64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,
                        64,64,64,64,64,64,64,64,64,64,64,62,64,64,64,63,52,53,54,55,56,57,58,59,60,61,64,64,64, 0,64,64,
                        64, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,64,64,64,64,64,
                        64,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,64,64,64,64,64,
                        64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,
                        64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,
                        64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,
                        64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64,64
                    };
                    const char* src = g_CloudQueued_data;
                    size_t slen = strlen(src);
                    size_t out_len = (slen/4)*3;
                    unsigned char* out = (unsigned char*)malloc(out_len);
                    size_t j = 0;
                    unsigned char block[4];
                    for (size_t i = 0; i < slen;) {
                        int k = 0;
                        for (; k < 4 && i < slen; ++i) {
                            unsigned char c = (unsigned char)src[i];
                            if (b64_table[c] != 64) block[k++] = b64_table[c];
                        }
                        if (k == 4) {
                            out[j++] = (block[0] << 2) | (block[1] >> 4);
                            if (src[i-2] != '=') out[j++] = (block[1] << 4) | (block[2] >> 2);
                            if (src[i-1] != '=') out[j++] = (block[2] << 6) | block[3];
                        }
                    }
                    lua_pushlstring(Lc, (const char*)out, j);
                    free(out);
                } else {
                    lua_pushstring(Lc, "");
                }
                lua_settable(Lc, -3);

                lua_pushstring(Lc, "message");
                lua_pushstring(Lc, g_CloudQueued_message ? g_CloudQueued_message : "");
                lua_settable(Lc, -3);

                if (lua_pcall(Lc, 2, 0, 0) != 0)
                {
                    dmLogError("Error running cloud callback: %s", lua_tostring(Lc, -1));
                    lua_pop(Lc, 1);
                }
                // keep listener persistent; do NOT DestroyCallback here
                dmScript::TeardownCallback(g_CloudListener);
            }

            Cloud_ResetQueued();
        }
    }
}

//
// Cloud Lua wrappers (iCloud only)
//

static int Cloud_IsSupported(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    lua_pushboolean(L, Cloud_IsSupportedImpl());
    return 1;
}

static int Cloud_SetListener(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    luaL_checktype(L, 1, LUA_TFUNCTION);
    bool ok = Cloud_SetListenerImpl(L, 1);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static int Cloud_Save(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    luaL_checktype(L, 1, LUA_TSTRING); // key
    luaL_checktype(L, 2, LUA_TSTRING); // data
    size_t data_len = 0;
    const char* key = lua_tostring(L, 1);
    const char* data = lua_tolstring(L, 2, &data_len);

    // optional callback at arg 3 - if provided we set it as listener (simple behavior)
    if (lua_gettop(L) >= 3 && lua_type(L, 3) == LUA_TFUNCTION) {
        Cloud_SetListenerImpl(L, 3);
    }

    bool ok = Cloud_SaveImpl(key, data, data_len, L, -1);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static int Cloud_Load(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    luaL_checktype(L, 1, LUA_TSTRING); // key
    const char* key = lua_tostring(L, 1);

    if (lua_gettop(L) >= 2 && lua_type(L, 2) == LUA_TFUNCTION) {
        Cloud_SetListenerImpl(L, 2);
    }

    bool ok = Cloud_LoadImpl(key, L, -1);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static int Cloud_Delete(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    luaL_checktype(L, 1, LUA_TSTRING); // key
    const char* key = lua_tostring(L, 1);

    if (lua_gettop(L) >= 2 && lua_type(L, 2) == LUA_TFUNCTION) {
        Cloud_SetListenerImpl(L, 2);
    }

    bool ok = Cloud_DeleteImpl(key, L, -1);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

static int Cloud_Sync(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    if (lua_gettop(L) >= 1 && lua_type(L, 1) == LUA_TFUNCTION) {
        Cloud_SetListenerImpl(L, 1);
    }
    bool ok = Cloud_SyncImpl(L, -1);
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

const luaL_reg lua_register[] =
{
    {"cloud_is_supported", Cloud_IsSupported},
    {"cloud_set_listener", Cloud_SetListener},
    {"cloud_save", Cloud_Save},
    {"cloud_load", Cloud_Load},
    {"cloud_delete", Cloud_Delete},
    {"cloud_sync", Cloud_Sync},
    {0, 0}
};

static dmExtension::Result CloudAppInitialize(dmExtension::AppParams* params)
{
    Cloud_ResetQueued();
    return dmExtension::RESULT_OK;
}

static dmExtension::Result CloudAppFinalize(dmExtension::AppParams* params)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result CloudInitialize(dmExtension::Params* params)
{
    lua_State* L = params->m_L;
    int top = lua_gettop(L);
    luaL_register(L, "icloud", lua_register);
    lua_pop(L, 1);
    assert(top == lua_gettop(L));
    return dmExtension::RESULT_OK;
}

static dmExtension::Result CloudUpdate(dmExtension::Params* params)
{
    Cloud_TriggerCallback();
    return dmExtension::RESULT_OK;
}

static dmExtension::Result CloudFinalize(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

DM_DECLARE_EXTENSION(icloud, "icloud", CloudAppInitialize, CloudAppFinalize, CloudInitialize, CloudUpdate, 0, CloudFinalize);

#endif // DM_PLATFORM_IOS