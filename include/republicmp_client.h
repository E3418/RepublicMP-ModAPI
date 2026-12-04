/* Finds RepublicMP from a mod (optional helper; Windows).
 *
 * MIT License - Copyright (c) 2026 E3418.
 *
 * RepublicMP may be absent (a player without it), or start after your mod.
 * RepublicMP_Connect() answers NULL then; ask again later (once per session
 * start, say). RepublicMP_Send() is the whole pattern in one call. */
#ifndef REPUBLICMP_CLIENT_H
#define REPUBLICMP_CLIENT_H

#include <windows.h>
#include "republicmp_mod_api.h"

#ifdef __cplusplus
extern "C" {
#endif

static const RepublicMP_Api* g_republicmpApi = 0;

/* The API table, or NULL when RepublicMP is not loaded (or too old). */
static const RepublicMP_Api* RepublicMP_Connect(void)
{
    if (g_republicmpApi) return g_republicmpApi;
    HMODULE dll = GetModuleHandleW(L"RepublicMP.dll");
    if (!dll) return 0;
    RepublicMP_GetApiFn get = (RepublicMP_GetApiFn)GetProcAddress(dll, REPUBLICMP_GETAPI_EXPORT);
    if (!get) return 0;
    g_republicmpApi = get(REPUBLICMP_API_VERSION);
    return g_republicmpApi;
}

/* In a session: sends the command (the handler registered for `name` makes the
 * change on every PC, this one included) and returns 1. Otherwise returns 0 and
 * the caller makes the change itself:
 *
 *     if (!RepublicMP_Send("mymod.move", &msg, sizeof msg)) MoveBuilding(&msg);
 *
 * and the handler registered for "mymod.move" calls MoveBuilding too. */
static int RepublicMP_Send(const char* name, const void* data, unsigned size)
{
    const RepublicMP_Api* api = RepublicMP_Connect();
    return api && api->IsSession() && !api->IsApplying() && api->SendCommand(name, data, size);
}

#ifdef __cplusplus
}
#endif

#endif /* REPUBLICMP_CLIENT_H */
