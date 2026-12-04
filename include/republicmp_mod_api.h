/* RepublicMP mod API, version 1.
 *
 * MIT License - Copyright (c) 2026 E3418. See LICENSE in this repository.
 * This header and the files beside it are free to use in any mod. They give
 * no rights to RepublicMP.dll itself.
 *
 * What it is for: RepublicMP runs one simulation on every PC of a multiplayer
 * session. A mod that changes the game (moves a building, adds a tool, runs its
 * own rules) has to make the same change on every PC at the same moment. The
 * mod describes the change as a small "command"; RepublicMP carries it to every
 * PC and calls the mod's handler there, on the game's main thread, at the same
 * tick and in the same order.
 *
 * Plain C: structs of fixed size, no C++ types, nothing allocated across the
 * boundary. Works whichever loader started the mod.
 */
#ifndef REPUBLICMP_MOD_API_H
#define REPUBLICMP_MOD_API_H

#ifdef __cplusplus
extern "C" {
#endif

/* The version this header describes. RepublicMP_GetApi(wanted) returns a table
 * when the DLL can serve that version, else NULL. A new version only appends
 * to the table: check structSize before using a function added later. */
#define REPUBLICMP_API_VERSION 1u

/* A command's name: 1..47 characters of A-Z a-z 0-9 . _ - ; start it with your
 * mod's own prefix ("anarchy.move") so two mods never meet on one name. */
#define REPUBLICMP_COMMAND_NAME_MAX 47u
/* The most bytes of data one command may carry. */
#define REPUBLICMP_COMMAND_DATA_MAX 16384u

/* Runs on EVERY PC (the sender's too), on the game's main thread, at the same
 * tick and in the same order. `player` is who sent it (0 the host).
 *
 * It must give the same result on every PC: it may use `data` and the game's
 * state, and nothing that differs between PCs (the clock, your own random
 * numbers, the camera, the mouse, which window is open, files). `data` is only
 * valid during the call. */
typedef void (*RepublicMP_CommandHandler)(int player, const void* data, unsigned size, void* user);

typedef struct RepublicMP_Api {
    unsigned structSize; /* sizeof(RepublicMP_Api) as the DLL knows it */
    unsigned apiVersion; /* the version served (REPUBLICMP_API_VERSION) */

    /* 1 while a multiplayer session runs on this PC (host or player), else 0. */
    int (*IsSession)(void);

    /* 1 while this thread runs a command's handler (so code the handler calls
     * can tell it must not send the action again), else 0. */
    int (*IsApplying)(void);

    /* This PC's player number: 0 the host (also outside a session), 1.. the
     * players. -1 for a player that has not heard from the host yet. */
    int (*LocalPlayer)(void);

    /* The simulation's tick count: the same on every PC at the same moment of
     * the game. 0 outside a session. */
    unsigned long long (*CurrentTick)(void);

    /* Registers the handler for `name`. Do it at start (from RepublicMP_ModInit
     * or right after RepublicMP_Connect), before a session begins, and on every
     * PC with the same name. Returns 1 on success, 0 when the name is invalid or
     * already taken. `user` is passed back to the handler. */
    int (*RegisterCommand)(const char* name, RepublicMP_CommandHandler handler, void* user);

    /* Sends a command. Returns 1 when it was queued: it will run on EVERY PC,
     * this one included, at a later tick boundary - so do NOT also make the
     * change yourself. Returns 0 when there is no session (make the change
     * yourself, as without multiplayer) or the command is invalid. */
    int (*SendCommand)(const char* name, const void* data, unsigned size);

    /* A line in RepublicMP's log, prefixed "modapi". */
    void (*Log)(const char* text);
} RepublicMP_Api;

/* Exported by RepublicMP.dll: the table, or NULL when `wantedVersion` is newer
 * than the DLL serves. The pointer stays valid for the life of the process. */
typedef const RepublicMP_Api* (*RepublicMP_GetApiFn)(unsigned wantedVersion);
#define REPUBLICMP_GETAPI_EXPORT "RepublicMP_GetApi"

/* Optional export of YOUR mod: RepublicMP finds it in every DLL of the game's
 * process after it starts (and again when a session starts) and calls it once
 * with the table, whatever loader started the mod. Register your commands
 * here. Return 0 for success; non-zero says "do not use multiplayer with me". */
typedef int (*RepublicMP_ModInitFn)(const RepublicMP_Api* api);
#define REPUBLICMP_MODINIT_EXPORT "RepublicMP_ModInit"

#ifdef __cplusplus
}
#endif

#endif /* REPUBLICMP_MOD_API_H */
