/* A complete minimal mod that uses the RepublicMP mod API.
 *
 * MIT License - Copyright (c) 2026 E3418.
 *
 * What it shows, and how to see it in a two-PC session:
 *   - a command: press F10 (with the game's window in front). Every PC writes
 *     "example.say: hello from player N (said K)" to its RepublicMP log, at the
 *     same tick;
 *   - its own state: K, how many times anything was said. Every PC counts it in
 *     the command's handler, so it stays the same everywhere;
 *   - that state in the save: a joining player and a re-sync load the host's K;
 *   - that state in the desync check: if one PC's K differed, the session would
 *     report "mods' state";
 *   - a tick handler: every 600 ticks each PC writes "example: tick T, said K" -
 *     the same T and K on every PC.
 *
 * Build here (MSVC, x64): cl /LD /W4 /I..\..\include example_mod.c user32.lib /Fe:example_mod.dll
 * Load it with any mod loader, or list it in RepublicMP's mods.txt (the proxy
 * loads the DLL; RepublicMP then finds RepublicMP_ModInit in it).
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>
#include <windows.h>
#include "republicmp_mod_api.h"

/* The loader looks up the exact export names, including in C++ builds. */
#ifdef __cplusplus
#define EXAMPLE_EXPORT extern "C" __declspec(dllexport)
#else
#define EXAMPLE_EXPORT __declspec(dllexport)
#endif

/* ModInit supplies this table before starting the F10 thread.
 * It stays valid for the life of the process. */
static const RepublicMP_Api* g_api;

/* In single player the key thread may run DoSay while the game reads or
 * saves the counter. Use one atomic snapshot for each operation. */
static volatile LONG g_said = 0;

static unsigned Said(void)
{
    return (unsigned)InterlockedCompareExchange(&g_said, 0, 0);
}

/* What the command carries. Fixed-size, no pointers: it is sent as bytes. */
typedef struct SayMsg {
    char text[64];
} SayMsg;

/* The wire format is a NUL-terminated UTF-8 string, at most 63 bytes.
 * Reject an oversized message instead of splitting a multibyte character. */
static int MessageLength(const char* text, size_t capacity)
{
    size_t n = strnlen(text, capacity);
    if (n == capacity) return -1;
    if (n && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)n, NULL, 0))
        return -1;
    return (int)n;
}

static void Log(const char* line)
{
    if (g_api) g_api->Log(line);
}

/* The change itself. It runs in single player, and in a session it runs inside
 * the command's handler on every PC - the same code, never two versions. */
static void DoSay(const SayMsg* msg)
{
    char line[128];
    unsigned count = (unsigned)InterlockedIncrement(&g_said);
    _snprintf(line, sizeof(line), "example.say: %s (said %u)", msg->text, count);
    line[sizeof(line) - 1] = 0;
    Log(line);
}

/* Runs on every PC, at the same tick. Only `data` and the game's state may
 * decide what it does. The data comes from another PC: check it. */
static void OnSay(int player, const void* data, unsigned size, void* user)
{
    SayMsg msg;
    (void)player;
    (void)user;
    if (!g_api || !data || size != sizeof(SayMsg)) return;
    memcpy(&msg, data, sizeof(msg));
    if (MessageLength(msg.text, sizeof msg.text) < 0) return;
    DoSay(&msg);
}

/* Your tool calls this where it used to act at once. */
EXAMPLE_EXPORT void Example_Say(const char* text)
{
    SayMsg msg;
    int length;
    if (!g_api || !text) return;
    length = MessageLength(text, sizeof msg.text);
    if (length < 0) {
        Log("example.say rejected: expected up to 63 bytes of UTF-8");
        return;
    }
    memset(&msg, 0, sizeof(msg));
    memcpy(msg.text, text, (size_t)length);
    /* Use the table supplied by ModInit even when discovery by DLL name fails. */
    if (!g_api->IsSession() || g_api->IsApplying()) {
        DoSay(&msg);
    } else if (!g_api->SendCommand("example.say", &msg, sizeof msg)) {
        Log("example.say rejected by SendCommand");
    }
}

/* After every simulation tick, on every PC. */
static void OnTick(unsigned long long tick, void* user)
{
    (void)user;
    if (tick % 600 == 0) {
        char line[96];
        _snprintf(line, sizeof(line), "example: tick %llu, said %u", tick, Said());
        line[sizeof(line) - 1] = 0;
        Log(line);
    }
}

/* The state in the save. */
static void OnSaveWrite(void* user)
{
    char value[16];
    (void)user;
    if (!g_api) return;
    _snprintf(value, sizeof(value), "%u", Said());
    value[sizeof(value) - 1] = 0;
    if (!g_api->SavePut("said", value)) Log("example: could not save said");
}

/* Only the unsigned decimal representation written above is valid. */
static int ReadCount(const char* text, unsigned* count)
{
    unsigned n = 0;
    if (!*text) return 0;
    while (*text) {
        unsigned digit = (unsigned)(*text++ - '0');
        if (digit > 9 || n > (UINT_MAX - digit) / 10) return 0;
        n = n * 10 + digit;
    }
    *count = n;
    return 1;
}

static void OnSaveRead(int found, void* user)
{
    /* SaveGet values can be 4000 characters long. Check the entire value. */
    char value[4001] = {0};
    unsigned count = 0;
    (void)user;
    if (!g_api) return;
    if (found && g_api->SaveGet("said", value, sizeof value) &&
        (!memchr(value, 0, sizeof value) || !ReadCount(value, &count)))
        Log("example: invalid said value, using zero");
    InterlockedExchange(&g_said, (LONG)count);
}

/* The state in the desync check. */
static unsigned long long OnStateHash(void* user)
{
    (void)user;
    return Said();
}

/* The "tool" of this example: F10 says something. A real mod would act on a
 * click in its own window or tool instead. */
static int GameInFront(void)
{
    DWORD pid = 0;
    HWND front = GetForegroundWindow();
    if (!front) return 0;
    GetWindowThreadProcessId(front, &pid);
    return pid == GetCurrentProcessId();
}

static DWORD WINAPI KeyThread(LPVOID unused)
{
    int wasDown = 0;
    (void)unused;
    for (;;) {
        int down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        if (down && !wasDown && GameInFront()) {
            char text[64];
            _snprintf(text, sizeof(text), "hello from player %d", g_api->LocalPlayer());
            text[sizeof(text) - 1] = 0;
            Example_Say(text);
        }
        wasDown = down;
        Sleep(30);
    }
}

/* RepublicMP finds this export in every DLL of the process, whichever loader
 * started it, and calls it once. Register everything here. */
EXAMPLE_EXPORT int RepublicMP_ModInit(const RepublicMP_Api* api)
{
    HANDLE thread;
    if (!api || api->structSize < offsetof(RepublicMP_Api, RegisterStateHash) + sizeof api->RegisterStateHash ||
        api->apiVersion < REPUBLICMP_API_VERSION || !api->RegisterStateHash ||
        !api->Log || !api->IsSession || !api->IsApplying || !api->LocalPlayer ||
        !api->SendCommand || !api->RegisterCommand || !api->RegisterTick ||
        !api->RegisterSave || !api->SavePut || !api->SaveGet)
        return 1;
    if (g_api) return g_api == api ? 0 : 1;
    if (!api->RegisterCommand("example.say", OnSay, 0) || !api->RegisterTick(OnTick, 0) ||
        !api->RegisterSave("example", OnSaveWrite, OnSaveRead, 0) ||
        !api->RegisterStateHash("example", OnStateHash, 0)) {
        api->Log("example: callback registration failed");
        return 1;
    }
    g_api = api;
    thread = CreateThread(0, 0, KeyThread, 0, 0, 0);
    if (!thread) {
        g_api = NULL;
        api->Log("example: could not start key thread");
        return 1;
    }
    CloseHandle(thread);
    api->Log("example mod ready (press F10)");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    (void)module;
    (void)reason;
    (void)reserved;
    return TRUE;
}
