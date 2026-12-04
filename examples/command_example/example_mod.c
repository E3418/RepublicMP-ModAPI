/* A complete minimal mod that uses the RepublicMP mod API.
 *
 * MIT License - Copyright (c) 2026 E3418.
 *
 * It has one action, "example.say": in single player it writes a line to the
 * mod's log; in a multiplayer session the same line is written on EVERY PC, at
 * the same tick, because the action goes through a RepublicMP command.
 *
 * Build (MSVC, x64):   cl /LD /W4 example_mod.c /Fe:example_mod.dll
 * Load it with any mod loader, or list it in RepublicMP's mods.txt.
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "republicmp_client.h"

/* What the command carries. Fixed-size, no pointers: it is sent as bytes. */
typedef struct SayMsg {
    char text[64];
} SayMsg;

/* The change itself. It runs in single player, and in a session it runs inside
 * the command's handler on every PC - the same code, never two versions. */
static void DoSay(const SayMsg* msg)
{
    char line[96];
    _snprintf(line, sizeof(line), "example.say: %s", msg->text);
    line[sizeof(line) - 1] = 0;
    const RepublicMP_Api* api = RepublicMP_Connect();
    if (api) api->Log(line);
}

/* Runs on every PC, at the same tick. Only `data` and the game's state may
 * decide what it does. */
static void OnSay(int player, const void* data, unsigned size, void* user)
{
    (void)player;
    (void)user;
    if (size == sizeof(SayMsg)) DoSay((const SayMsg*)data);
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

/* RepublicMP finds this export in every DLL of the process, whichever loader
 * started it, and calls it once. Register your commands here. */
__declspec(dllexport) int RepublicMP_ModInit(const RepublicMP_Api* api)
{
    if (!api->RegisterCommand("example.say", OnSay, 0)) return 1;
    api->Log("example mod ready");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    (void)module;
    (void)reason;
    (void)reserved;
    return TRUE;
}
