# app_game_runtime

This adapter composes app_game with the Engine ABI, input mapping, native RGB565
drawing and diagnostic state. Its public dependency is examples_common. Private
dependencies are app_game and Raylib Lite. Only public headers cross component
boundaries. Relative includes support the Host source-list runner.

```c
const raylib_lite_game_module_v1_t *module = app_game_runtime_module();
```

The getter returns an immutable borrowed descriptor. The Engine owns zeroed
state_size bytes for each initialized instance, including the model and held
key masks. Four completion bits per team size live in this adapter until
the Host process or native module restarts. The hash intentionally excludes
campaign history. It serializes callbacks on one loop through shutdown. Do not call
from an ISR or retain a borrowed callback argument. No adapter heap allocation,
worker or external asset directory is required. Initialization uses built-in
sprites and returns zero. The renderer borrows a framebuffer for one drawing
pass and returns -1 if the size, stride or target is unavailable. State JSON
returns the byte length excluding NUL or -1 for insufficient or invalid output
storage. The caller supplies capacity including NUL. No independent deadlines
are added to the Engine callbacks.

| Action code | Behavior |
| --- | --- |
| 0, 1, 2 | Engine left, right, jump on the active seat, respecting press and release |
| 3, 4 | Toggle pause or reset the current count |
| 12 through 16 | Start with code minus 10 seats |
| 20 through 25 | Select a zero-based seat by subtracting 20 |
| 32 + 8 × seat + mask | Replace held keys for one seat. Left, right and jump have weights 1, 2, 4 |
| 81 through 84 | Start a level in the meadow, retaining the current team size |
| 85 | Advance after a win. The fourth level wraps back to the first |
| 96 + mask | Host-only hot reload. Merge previous completion marks immediately after the team-size action, in the same input batch before the first tick. This restores display history only |

Custom commands take effect on press. Out-of-range seats are ignored. The
browser releases old seat masks before switching. Embedded sprites in
private/art.inc use row runs with 4-bit coverage over RGB565. The controller
page requests the native frame and diagnostic fields using the Host HTTP API.
All contacts, movement and level decisions come from the native game. The
preview uses browser audio only for short local responses to state changes.
