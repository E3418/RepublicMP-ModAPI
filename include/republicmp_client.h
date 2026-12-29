/* Finds RepublicMP from a mod (optional helper; Windows).
 *
 * MIT License - Copyright (c) 2026 E3418.
 *
 * RepublicMP may be absent (a player without it), or start after your mod.
 * RepublicMP_Connect() answers NULL then; ask again later (once per session
 * start, say). If ModInit supplied a table, prefer RepublicMP_SendWithApi()
 * so a failed second lookup cannot turn an online action into a local one. */
#ifndef REPUBLICMP_CLIENT_H
#define REPUBLICMP_CLIENT_H

#include <windows.h>
#include <psapi.h>
#include <stddef.h>
#include "republicmp_mod_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The DLL owns the table for the process lifetime. A worker and the game
 * thread can discover it concurrently. Never cache a failed lookup. */
static PVOID volatile g_republicmpApi = 0;

static __inline const RepublicMP_Api* RepublicMP_Bind(const RepublicMP_Api* api)
{
    PVOID previous = InterlockedCompareExchangePointer(&g_republicmpApi, (PVOID)api, NULL);
    return previous ? (const RepublicMP_Api*)previous : api;
}

/* Check the size before reading a function from an older, shorter table. */
#define REPUBLICMP_HAS(api, member) \
    ((api)->structSize >= offsetof(RepublicMP_Api, member) + sizeof((api)->member) && (api)->member)

/* The API table, or NULL when RepublicMP is not loaded (or too old). Looks for
 * RepublicMP.dll by name first, then for any DLL in the process that exports
 * RepublicMP_GetApi (a renamed copy, a test build). */
static __inline const RepublicMP_Api* RepublicMP_Connect(void)
{
    RepublicMP_GetApiFn get = 0;
    HMODULE dll;
    const RepublicMP_Api* cached = RepublicMP_Bind(NULL);
    if (cached) return cached;
    dll = GetModuleHandleW(L"RepublicMP.dll");
    if (dll) get = (RepublicMP_GetApiFn)GetProcAddress(dll, REPUBLICMP_GETAPI_EXPORT);
    if (!get) {
        HMODULE mods[1024];
        DWORD needed = 0, i, n;
        if (K32EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
            n = needed / sizeof(HMODULE);
            if (n > sizeof(mods) / sizeof(mods[0])) n = sizeof(mods) / sizeof(mods[0]);
            for (i = 0; i < n && !get; i++) get = (RepublicMP_GetApiFn)GetProcAddress(mods[i], REPUBLICMP_GETAPI_EXPORT);
        }
    }
    return RepublicMP_Bind(get ? get(REPUBLICMP_API_VERSION) : NULL);
}

/* Zero is the only result that permits local execution. This keeps the old
 * if (!RepublicMP_Send(...)) idiom safe. Check QUEUED explicitly for success. */
enum RepublicMP_SendResult {
    REPUBLICMP_SEND_REJECTED = -1,
    REPUBLICMP_SEND_LOCAL = 0,
    REPUBLICMP_SEND_QUEUED = 1
};

/* Use the supplied table directly, including from another translation unit.
 * Missing or incomplete tables are errors when the caller expects an API. */
static __inline int RepublicMP_SendWithApi(const RepublicMP_Api* api, const char* name,
                                           const void* data, unsigned size)
{
    if (!api || !REPUBLICMP_HAS(api, SendCommand) || api->apiVersion < REPUBLICMP_API_VERSION ||
        !api->IsSession || !api->IsApplying)
        return REPUBLICMP_SEND_REJECTED;
    if (!api->IsSession() || api->IsApplying()) return REPUBLICMP_SEND_LOCAL;
    return api->SendCommand(name, data, size) ? REPUBLICMP_SEND_QUEUED : REPUBLICMP_SEND_REJECTED;
}

/* For optional integrations only: absence of the mod permits local play. */
static __inline int RepublicMP_Send(const char* name, const void* data, unsigned size)
{
    const RepublicMP_Api* api = RepublicMP_Connect();
    if (!api) return REPUBLICMP_SEND_LOCAL;
    return RepublicMP_SendWithApi(api, name, data, size);
}

#ifdef __cplusplus
}
#endif

#endif /* REPUBLICMP_CLIENT_H */
