# RepublicMP mod API (version 1)

## Why a mod needs it

RepublicMP does not send the game's state around. Every PC runs the **same
simulation**, and the players' actions are sent as small *commands* that every
PC makes at the same tick, in the same order. A mod that changes the game on
one PC only (moves a building, spawns a vehicle, changes a rule) makes the PCs
differ: a desync.

With this API your mod turns such an action into a command. RepublicMP carries
it, and calls your handler on **every** PC, including the sender's.

What RepublicMP cannot do for you: it cannot know what your mod changes. Your
mod must make its changes inside the handler, and the handler must be
deterministic (see "Rules").

## How RepublicMP finds your mod

RepublicMP does not care which loader started your mod. When it starts, and
again after every world load, it looks at every DLL in the game's process; any
that exports `RepublicMP_ModInit` is called once with the API table:

```c
__declspec(dllexport) int RepublicMP_ModInit(const RepublicMP_Api* api)
{
    api->RegisterCommand("mymod.move", OnMove, 0);
    return 0;               /* non-zero: "do not use multiplayer with me" */
}
```

You can also look RepublicMP up yourself (`RepublicMP_Connect()` in
`republicmp_client.h`, or `GetProcAddress(RepublicMP.dll, "RepublicMP_GetApi")`).
If RepublicMP is not loaded, it answers NULL: your mod works as it did.

## Commands

```c
int RegisterCommand(const char* name, RepublicMP_CommandHandler handler, void* user);
int SendCommand(const char* name, const void* data, unsigned size);
```

- **name**: 1 to 47 characters of `A-Z a-z 0-9 . _ -`. Start it with your mod's
  prefix. Every PC must have the same commands registered under the same names.
- **data**: at most 16384 bytes. It is copied; send plain bytes, no pointers
  (a pointer on your PC means nothing on another).
- **SendCommand** returns 1 when the command was queued. It will run on every PC,
  this one included, at a later tick boundary. **Do not also make the change
  yourself.** It returns 0 when there is no session (make the change yourself,
  as without multiplayer) or the command is invalid.
- **handler(player, data, size, user)** runs on the game's main thread, on every
  PC, at the same tick, in the same order as the other commands. `player` is who
  sent it (0 the host, 1.. the players).

The helper in `republicmp_client.h` does the send-or-run pattern:

```c
if (!RepublicMP_Send("mymod.move", &msg, sizeof msg)) MoveBuilding(&msg);
```

and your handler calls the same `MoveBuilding`. One code path, never two.

## Rules for a handler

The handler must give the same result on every PC. It may use `data` and the
game's state. It must not depend on anything that differs between PCs:

- the clock or timers, your own random numbers, the camera, the mouse, which
  window is open, which tool is selected, files and settings on disk;
- the order of anything stored by pointer (heap addresses differ);
- floating-point shortcuts that change from CPU to CPU (RepublicMP pins the
  game's own math; yours is your responsibility).

If a command's handler is missing on a PC (the mod is not installed there),
the command is not made there and RepublicMP logs it: the PCs now differ. **Every
player needs the same mods, the same files.** RepublicMP lists the other mods'
DLLs in its log and warns at a join when two PCs' lists differ.

A handler that crashes is caught and logged by RepublicMP (the game goes on),
but the change was not made on that PC.

## Buildings and vehicles

A pointer to a building means nothing on another PC. Put a **reference** in your
command instead:

```c
unsigned long long ref = api->BuildingRef(building);   /* on the clicking PC  */
void* building = api->BuildingFromRef(ref);             /* in the handler, every PC */
```

A reference is the object's place in the world's list plus a check of its id,
so it names the same object on every PC of a session. `FromRef` answers NULL
when the object is gone; your handler must then do nothing. 0 is "none".
`VehicleRef` / `VehicleFromRef` work the same way. Main thread.

## Random numbers

Your own `rand()` gives different numbers on every PC. Use:

```c
unsigned r = api->Random(key);
```

The number comes from the session's seed, the current tick and `key`: the same
key at the same tick gives the same number on every PC. Nothing is taken from
the game's own random stream, and there is no state to keep in step. Use a
different key for each draw within one tick (for example a building's
reference plus a counter).

## Every tick

```c
api->RegisterTick(OnTick, user);
void OnTick(unsigned long long tick, void* user);
```

Called on the main thread after every simulation tick: in single player too,
and in a session at the same tick on every PC. This is the place for a mod's
own rules (growth, decay, timers). The same rules as for a command's handler;
inside it `IsApplying()` is 1. At most 16 tick handlers in all.

## Your data in the save

A joining player and a re-sync load the **host's** save. Your mod's state must
be in it, or the joining PC starts from a different state.

Register the callbacks in `RepublicMP_ModInit` with
`api->RegisterSave("mymod", OnWrite, OnRead, NULL)`. Return an error if
registration fails. Here `api` is the table you kept at startup and `count`
is an unsigned counter owned by the game thread.

```c
#include <limits.h>
#include <stdio.h>
#include <string.h>

static unsigned count;

void OnWrite(void* user) {
    char v[16];
    (void)user;
    snprintf(v, sizeof v, "%u", count);
    if (!api->SavePut("count", v)) api->Log("mymod: could not save count");
}

void OnRead(int found, void* user) {
    char v[4001] = {0};
    unsigned n = 0;
    (void)user;
    count = 0;
    if (!found || !api->SaveGet("count", v, sizeof v)) return;
    if (!v[0] || !memchr(v, 0, sizeof v)) return;
    for (size_t i = 0; v[i]; ++i) {
        unsigned digit = (unsigned)(v[i] - '0');
        if (digit > 9 || n > (UINT_MAX - digit) / 10) return;
        n = n * 10 + digit;
    }
    count = n;
}
```

- Call `SavePut` inside `OnWrite` while the game saves.
- `OnRead` runs after **every** load. The example starts at zero if the
  key is missing, the value is malformed or the number is out of range.
- Keys: like command names. Values: text, one line, at most 4000 characters.
- The data goes into the save's `republicmp.ini`, section `[mods]`, as
  `mymod.count=37` when the counter is 37.

## Your state in the desync check

Call `api->RegisterStateHash("mymod", OnHash, NULL)` during startup
and check its return value. For the counter above, the whole state is one number.

```c
unsigned long long OnHash(void* user) {
    (void)user;
    return count;
}
```

Called on every PC at each check (main thread). Return the same number when your
mod's state is the same. When two PCs' numbers differ, the session reports
"mods' state" and the log lists each mod's number, so the player can see which
mod parted.

When a player's list of mods differs from the host's (RepublicMP warns at the
join), the mods' state is not compared for that player: one PC has a hash the
other has not, and a re-sync cannot fix that. A missing mod that changes the
game still shows up as a desync of the game itself.

## Who may act where (Republics)

In a Republics session players can only act on their own land and buildings.
Check that the required functions are available before accepting a move.
Here `MayActOnPoint` is the last function the handler needs in the v1 table.
Define `ValidMove` to check coordinates and other rules of your mod.

```c
#include <stddef.h>
#include <string.h>

void OnMove(int player, const void* data, unsigned size, void* user) {
    MoveMsg m;
    void* b;
    (void)player;
    (void)user;
    if (!data || size != sizeof m) return;
    if (api->structSize < offsetof(RepublicMP_Api, MayActOnPoint) + sizeof api->MayActOnPoint ||
        !api->BuildingFromRef || !api->MayActOnBuilding || !api->MayActOnPoint) return;
    memcpy(&m, data, sizeof m);
    if (!ValidMove(&m)) return;
    b = api->BuildingFromRef(m.building);
    if (!b || !api->MayActOnBuilding(b)) return;
    if (!api->MayActOnPoint(m.x, m.y, m.z)) return;
    MoveBuilding(b, &m);
}
```

`MayActOnBuilding`, `MayActOnVehicle` and `MayActOnPoint` are about the player
who sent the command, so call them inside the handler; they answer 1 outside
one and whenever no such rule applies (ordinary co-op, single player). Check
before you change anything, and do nothing when the answer is 0: every PC
checks the same way, so every PC refuses the same command.

## Other functions

| Function | Use |
|---|---|
| `IsSession()` | 1 while a multiplayer session runs on this PC: actions must go through commands |
| `IsApplying()` | 1 while this thread runs one of your callbacks that run on every PC (a handler, a tick, the save, the hash): code it calls must not send again |
| `LocalPlayer()` | this PC's player number (0 the host and outside a session) |
| `CurrentTick()` | the simulation's tick count, the same on every PC at the same moment (0 outside a session) |
| `Log(text)` | a line in RepublicMP's log, prefixed `modapi` |

## Versioning

`RepublicMP_GetApi(wanted)` returns a table if the DLL supports that version,
otherwise NULL. Versions stay available while mods use them. New functions
are appended to the table. Even two v1 builds can have different table
sizes. Earlier v1 headers ended before `MayActOnBuilding`.

Check `structSize` against the end of the last member you need **before**
reading any required function pointers, then check each pointer for NULL.
If your mod depends on these functions, fail initialization when any are
missing so all players use the same rules.

## Support and limits

- In C++, define the entry point as `extern "C" __declspec(dllexport) int
  RepublicMP_ModInit(const RepublicMP_Api* api)` so the loader finds the
  exact export name `RepublicMP_ModInit`.
- Every callback runs behind a guard: a crash in your code is a log line and a
  call not made on that PC (the PCs then differ and the session says so), not a
  closed game. Do not rely on it: fix the crash.
- Do not unload your DLL while the game runs: RepublicMP keeps your handlers.
- The data of a command comes from another PC: check its size and contents.
- RepublicMP is closed source; this API is the supported way to work with it.
  Do not patch RepublicMP.dll or call into it by address.
