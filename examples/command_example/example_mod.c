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
 * Build (MSVC, x64):   cl /LD /W4 example_mod.c user32.lib /Fe:example_mod.dll
 * Load it with any mod loader, or list it in RepublicMP's mods.txt (the proxy
 * loads the DLL; RepublicMP then finds RepublicMP_ModInit in it).
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "republicmp_client.h"

/* The mod's state: what decides what it does. Changed only in the handler. */
static unsigned g_said = 0;

/* What the command carries. Fixed-size, no pointers: it is sent as bytes. */
typedef struct SayMsg {
    char text[64];
} SayMsg;

static void Log(const char* line)
{
    const RepublicMP_Api* api = RepublicMP_Connect();
    if (api) api->Log(line);
}

/* The change itself. It runs in single player, and in a session it runs inside
 * the command's handler on every PC - the same code, never two versions. */
static void DoSay(const SayMsg* msg)
{
    char line[128];
    g_said++;
    _snprintf(line, sizeof(line), "example.say: %s (said %u)", msg->text, g_said);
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
    if (size != sizeof(SayMsg)) return;
    memcpy(&msg, data, sizeof(msg));
    msg.text[sizeof(msg.text) - 1] = 0;
    DoSay(&msg);
}

/* Your tool calls this where it used to act at once. */
__declspec(dllexport) void Example_Say(const char* text)
{
    SayMsg msg;
    memset(&msg, 0, sizeof(msg));
    strncpy(msg.text, text, sizeof(msg.text) - 1);
    /* In a session: sent, and OnSay makes it on every PC. Otherwise: make it here. */
    if (!RepublicMP_Send("example.say", &msg, sizeof(msg))) DoSay(&msg);
}

/* After every simulation tick, on every PC. */
static void OnTick(unsigned long long tick, void* user)
{
    (void)user;
    if (tick % 600 == 0) {
        char line[96];
        _snprintf(line, sizeof(line), "example: tick %llu, said %u", tick, g_said);
        line[sizeof(line) - 1] = 0;
        Log(line);
    }
}

/* The state in the save. */
static void OnSaveWrite(void* user)
{
    char value[16];
    const RepublicMP_Api* api = RepublicMP_Connect();
    (void)user;
    _snprintf(value, sizeof(value), "%u", g_said);
    value[sizeof(value) - 1] = 0;
    if (api) api->SavePut("said", value);
}

static void OnSaveRead(int found, void* user)
{
    char value[16];
    const RepublicMP_Api* api = RepublicMP_Connect();
    (void)user;
    g_said = 0; /* a save without our data starts from nothing, on every PC */
    if (found && api && api->SaveGet("said", value, sizeof(value))) g_said = (unsigned)strtoul(value, 0, 10);
}

/* The state in the desync check. */
static unsigned long long OnStateHash(void* user)
{
    (void)user;
    return g_said;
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
            const RepublicMP_Api* api = RepublicMP_Connect();
            char text[64];
            _snprintf(text, sizeof(text), "hello from player %d", api ? api->LocalPlayer() : 0);
            text[sizeof(text) - 1] = 0;
            Example_Say(text);
        }
        wasDown = down;
        Sleep(30);
    }
}

/* RepublicMP finds this export in every DLL of the process, whichever loader
 * started it, and calls it once. Register everything here. */
__declspec(dllexport) int RepublicMP_ModInit(const RepublicMP_Api* api)
{
    static int started = 0;
    if (!api->RegisterCommand("example.say", OnSay, 0)) return 1;
    api->RegisterTick(OnTick, 0);
    api->RegisterSave("example", OnSaveWrite, OnSaveRead, 0);
    api->RegisterStateHash("example", OnStateHash, 0);
    if (!started) {
        started = 1;
        CloseHandle(CreateThread(0, 0, KeyThread, 0, 0, 0));
    }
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
