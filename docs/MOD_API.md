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

RepublicMP does not care which loader started your mod. After it starts (and
again when a session starts) it looks at every DLL in the game's process; any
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

## Other functions

| Function | Use |
|---|---|
| `IsSession()` | 1 while a multiplayer session runs on this PC |
| `IsApplying()` | 1 while this thread runs a handler: code the handler calls must not send again |
| `LocalPlayer()` | this PC's player number (0 the host and outside a session) |
| `CurrentTick()` | the simulation's tick count, the same on every PC at the same moment |
| `Log(text)` | a line in RepublicMP's log, prefixed `modapi` |

## Versioning

`RepublicMP_GetApi(wanted)` returns a table when the DLL can serve that
version, else NULL. A later version only **appends** functions to the table;
check `structSize` before using a function newer than the version you built
against. A version is never removed while mods use it.

## Support and limits

- Version 1 carries commands only. Anything your mod keeps in memory that
  decides the simulation (its own entities, its own tick logic) is not yet
  saved with the world, sent to a joining player or checked for desyncs: for
  now, keep your mod's state derivable from the game's, or reset it at a load.
- RepublicMP is closed source; this API is the supported way to work with it.
  Do not patch RepublicMP.dll or call into it by address.
