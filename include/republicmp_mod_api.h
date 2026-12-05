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

/* Runs on the game's main thread after every simulation tick - in single player
 * too, and in a session at the same tick on every PC. `tick` counts the ticks
 * of the session (outside a session: of this PC's run). The same rules as for
 * a command's handler. */
typedef void (*RepublicMP_TickHandler)(unsigned long long tick, void* user);

/* The mod's own data in the save (see RegisterSave). */
typedef void (*RepublicMP_SaveWrite)(void* user);
typedef void (*RepublicMP_SaveRead)(int found, void* user);

/* The mod's state for the desync check (see RegisterStateHash). */
typedef unsigned long long (*RepublicMP_StateHash)(void* user);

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

    /* ---- Buildings and vehicles by a number every PC knows ----------------
     * A pointer means nothing on another PC; put a reference in a command
     * instead. 0 is "none". FromRef answers NULL when the object is gone (or the
     * reference was made in another world). Main thread. */
    unsigned long long (*BuildingRef)(const void* building);
    void* (*BuildingFromRef)(unsigned long long ref);
    unsigned long long (*VehicleRef)(const void* vehicle);
    void* (*VehicleFromRef)(unsigned long long ref);

    /* ---- Random numbers that are the same on every PC ----------------------
     * A number from the session's seed, the current tick and `key`: the same
     * key at the same tick gives the same number on every PC, and nothing is
     * drawn from the game's own stream. Use a different key for each draw of a
     * tick (an object's reference plus a counter, say). Outside a session it is
     * still a fine random number, just not the same on another run. */
    unsigned (*Random)(unsigned key);

    /* ---- Every simulation tick ----------------------------------------------
     * Registers a handler called after every tick (RepublicMP_TickHandler).
     * Returns 1, or 0 when there is no room (16 handlers). */
    int (*RegisterTick)(RepublicMP_TickHandler handler, void* user);

    /* ---- The mod's own data in the save -------------------------------------
     * So that a joining player (who loads the host's save) and a re-sync get
     * your mod's state too. `name` is your mod's prefix (same rules as a command
     * name). `write` is called while the game saves: call SavePut inside it.
     * `read` is called after every load, `found` 1 when the save had your data:
     * call SaveGet inside it. Keys: like command names. Values: text, one line,
     * at most 4000 characters (no line breaks). Returns 1, or 0 on a bad name. */
    int (*RegisterSave)(const char* name, RepublicMP_SaveWrite write, RepublicMP_SaveRead read, void* user);
    int (*SavePut)(const char* key, const char* value);
    int (*SaveGet)(const char* key, char* out, unsigned outSize);

    /* ---- The mod's state in the desync check ---------------------------------
     * `hash` is called on every PC at each check (main thread) and must return
     * the same number when your mod's state is the same: hash what decides the
     * simulation, not what only draws. When two PCs' numbers differ the session
     * reports "mods' state" and the log names each mod's number. */
    int (*RegisterStateHash)(const char* name, RepublicMP_StateHash hash, void* user);

    /* ---- Who may act where (Republics mode) ----------------------------------
     * In a Republics session each player builds and acts on their own republic's
     * land and buildings only. A command's handler asks, BEFORE it changes
     * anything, whether the player who sent the command may act on this
     * building, vehicle or point, and does nothing when the answer is 0.
     * Call them inside your command's handler (they are about that command's
     * sender); they answer 1 everywhere else and whenever no such rule applies
     * (an ordinary co-op session, single player). Main thread. */
    int (*MayActOnBuilding)(const void* building);
    int (*MayActOnVehicle)(const void* vehicle);
    int (*MayActOnPoint)(float x, float y, float z);
} RepublicMP_Api;

/* Exported by RepublicMP.dll: the table, or NULL when `wantedVersion` is newer
 * than the DLL serves. The pointer stays valid for the life of the process. */
typedef const RepublicMP_Api* (*RepublicMP_GetApiFn)(unsigned wantedVersion);
#define REPUBLICMP_GETAPI_EXPORT "RepublicMP_GetApi"

/* Optional export of YOUR mod: RepublicMP finds it in every DLL of the game's
 * process when it starts and again after every world load, and calls it once
 * with the table, whatever loader started the mod. Register everything here.
 * Return 0 for success; non-zero says "do not use multiplayer with me". */
typedef int (*RepublicMP_ModInitFn)(const RepublicMP_Api* api);
#define REPUBLICMP_MODINIT_EXPORT "RepublicMP_ModInit"

#ifdef __cplusplus
}
#endif

#endif /* REPUBLICMP_MOD_API_H */
