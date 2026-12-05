# RepublicMP Mod API

The public interface of RepublicMP, the multiplayer mod for
*Workers & Resources: Soviet Republic* (download and support:
[Discord](https://discord.gg/BRTAYNKAYu)). It lets **other
mods** take part in a multiplayer session: a mod describes a change as a small
command, and RepublicMP runs it on every PC at the same moment.

> The mod itself (`RepublicMP.dll`) is closed source. Only this interface, its
> documentation and the examples are open (MIT). Nothing here gives rights to the DLL.

## Status

**Version 1** (early). Needs **RepublicMP 0.8.13 or newer**; older versions
do not have the interface (`RepublicMP_GetApi` is not exported). What is in it:

- finding RepublicMP from a mod, whichever mod loader started the mod
  (TesmioLoader, a plugin folder, a proxy DLL, ...);
- commands: register a handler by name, send a command, and the handler runs
  on every PC at the same tick, in the same order;
- references to buildings and vehicles that name the same object on every PC;
- random numbers that are the same on every PC;
- a call after every simulation tick;
- the mod's own data in the save (so joining players and re-syncs get it);
- the mod's state in the desync check.

The interface only grows (see "Versioning" in the docs).

## Quick start

1. Add `include/republicmp_mod_api.h` and `include/republicmp_client.h` to your mod.
2. Export `RepublicMP_ModInit` and register your commands in it.
3. Where your tool used to change the game at once, call
   `RepublicMP_Send(name, data, size)`; when it returns 0 (no session), make
   the change yourself. The handler you registered makes the same change on every PC.

```c
if (!RepublicMP_Send("mymod.move", &msg, sizeof msg)) MoveBuilding(&msg);
```

A full working example is in [`examples/command_example`](examples/command_example).
The rules and the details are in [`docs/MOD_API.md`](docs/MOD_API.md).

## Layout

```
include/   republicmp_mod_api.h     the interface (C, fixed-size structs)
           republicmp_client.h      optional helper: find RepublicMP, send a command
examples/  command_example/         a minimal mod
docs/      MOD_API.md               how it works and the rules a mod must keep
```

## Contributing

Issues and pull requests are welcome. Contributions to this repository are
accepted under the MIT License. For anything about RepublicMP itself, use the
[Discord](https://discord.gg/BRTAYNKAYu).
