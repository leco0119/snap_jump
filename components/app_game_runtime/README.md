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
key masks. Each team size keeps its own completion mask until the Host
process or native module restarts. Bit `level - 1` in `cleared` records a
win. Bits 0–3 track the meadow, 4–7 the post office and 8–11 the mine.
Bits 12–15 track manual factory wins within the current local session.
The multiplayer codec and hot reload do not carry factory progress.
Only finishing the third section completes a mine level. Peers compare the
completion mask alongside the replay hash, which excludes history. The Engine
serializes callbacks on one loop through shutdown. Do not call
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
| 85 | Advance after a win. Both 3-4 and 4-4 wrap to 1-1. The solo page selects 4-1 explicitly after 3-4. |
| 87 through 90 | Start [Post Office](../app_game/README.md#post-office) levels 2-1 through 2-4 (IDs 5–8) with the current team size |
| 91 | Start Crazy Mine 3-1 (ID 9). Jump starts the train. |
| 92 through 94 | Start Crazy Mine 3-2 through 3-4 (IDs 10–12) in manual mode |
| 96 + mask | Host-only hot reload. Merge meadow marks (0–15) immediately after selecting team size, before the first tick |
| 112 + seat | Host-only local view. Draw this seat's marker and bell without changing input selection or the shared replay hash. The setting persists across restarts and falls back to the selected seat when out of range |
| 120 + seat | Cancel seat input, including primary input if active. In the post office this folds the net, clears the jump queue and discards any pending release |
| 128 + mask | Host-only hot reload. Merge post office marks (0–15) into bits 4–7 before the first tick |
| 144 | Host-only hot reload. Restore the 3-3 mark before the first tick |
| 145 | Single simulator only. Start 3-3 with practice inputs for the other seats. 93 restores manual play. Practice wins do not award a mark. |
| 146 / 147 | Host-only. Start 3-1 with practice teammates and wait at each local jump / restore the 3-1 completion mark before ticking. |
| 148 / 149 | Host-only. Start 3-2 or 3-4 with practice teammates. Only 3-2 waits at the local jump cues. |
| 150 / 151 | Host-only. Restore the 3-2 or 3-4 completion mark before ticking. |
| 152 | Toggle 75% speed in single-simulator mine practice without restarting. Manual and network play keep normal speed. |
| 153 / 154 | Local 4-1, crate and counterweight. Manual / practice |
| 155 / 156 | Local 4-2, two deliveries with a lane swap. Manual / practice |
| 157 / 158 | Local 4-3, three brake handoffs. Manual / practice |
| 159 / 160 | Local 4-4, return the empty lift. Manual / practice |

Custom commands take effect on press. Out-of-range seats are ignored.
The multiplayer launcher handles code 86 by restarting the current post
office or mine level, or 1-3 in the meadow and playing its fixed input sequence.
In the post office a zero mask can send a letter or launch a rider.
Use cancel on focus loss, disconnects and expired input. This preserves
flights underway. The solo page can keep a fully opened net held while
switching seats. Pause clears input for all seats and freezes the room.

Embedded sprites in private/art.inc use row runs with 4-bit coverage over
RGB565. The controller page requests the native frame and diagnostic fields
using the Host HTTP API.
All contacts, movement and level decisions come from the native game. The
preview uses browser audio only for short local responses to state changes.

## Post office diagnostics

For levels 5–8 the state JSON includes `mail`. Pad numbers are one-based,
with zero for no pad. Seats and legs are zero-based. The controller adds
one to a seat to display the hat number. For the rules behind each value,
see [app_game](../app_game/README.md#post-office).

- `owners` maps A–F to seats. `pad` records each player's current assigned
  pad when still. `start`, `end`, `pos` and `flight` describe each of
  three letter slots. `net` contains six charge counters in simulation
  ticks. `armed` and `release` are seat masks.
- In 2-2, `spring` selects the current launch pad or zero. `launched` is
  a seat mask and `seals` marks lit pads A, C and E.
- In 2-3, `round` advances from 0 through 3 on entry to each exchange.
  `swap` distinguishes the original order (0), exchange in progress (1)
  and settled formation (2). Read `owners` again for each new round.
  During a crossing, `targets` gives the unique pad required for each
  seat. Outside a crossing these entries are zero. Each `stops` entry
  gives the pad where that letter waits, 7 for a required stamp, or
  0 for no stop. Letters may reach their stops on different ticks.
  The native sign turns each destination green on arrival. It suppresses
  the outgoing arrow there until the crossing is complete.
- In 2-4, `returning` enables `mail.box` and clears the letter slots.
  `box.x` and `box.bar` use whole pixels. `leg` and `legs` give the
  current index and total. `mode` is waiting (0), carried (1), airborne
  (2), dropped (3) or delivered (4). `gate` marks a cleared bar and
  `drops` counts drops up to 255. `base` and `top` identify the current
  pair. `next_base` and `next_top` are -1 on the last leg.

## Two- to six-player snapshots on Host

From the project root, run `python tools/sim/duo.py --level 8 --players 2`
for outbound letters and the parcel relay. The launcher accepts levels 1–12 and
two or six independent simulators. See the [route and network tests](../../docs/development.md#云端邮局).

The [Python codec](../../tools/sim/duo_codec.py) binds the simulator DLL's
three `sj_duo_*_v1` entry points and its `sj_snapshot_size_v1` size query.
Each DLL has one live Host session, registered
by initialize and released on shutdown. Call the codec on that session's
simulation thread while the runtime is open. The device build excludes these
entry points. No Host context or pointer crosses the link.

- `Codec(runtime).pack()` exports the current roster. SJ v1 retains the
  two-seat meadow layout of 63 bytes. The 31-byte header includes the
  map, phase and bridge flags, counters, camera,
  plate and progress masks, current completion bits and primary input. Each
  16-byte player entry includes exact subpixel positions and velocities,
  contact, facing, local action mask, held seat mask and movement timers.
  The other seat is the only possible shoulder support. Width and exit come
  from the shared map. Integers use little-endian byte order. A four-byte
  CRC-32 detects accidental corruption before decoding. The base64 string
  occupies 92 ASCII characters.
- `pack_bytes()` returns the same snapshot and CRC directly as bytes.
  The simulator uses these bytes for its binary stream. The host adapter
  computes changes between successive states once per update, outside C.
  Decoding and interpolation accept either the original string or the
  reconstructed bytes and validate the same complete snapshot checksum.
- SJ v2 uses the same 31-byte prefix plus one roster byte for 3–6 meadow players.
  The high nibble stores the player count and the low nibble stores the
  active seat. Each 10-byte player record packs position, support, facing
  and jump mode into 32 bits, signed velocities into 16 bits and contact,
  keys and timers into 32 bits. Support uses zero for no carrier or the
  one-based carrier number. With six players the record set, header and
  CRC-32 total 96 bytes, or 128 ASCII characters after base64 encoding.
  This size excludes transport framing.
- SJ v3 covers 2-1. SJ v4 covers 2-2 and 2-4. SJ v5 covers only 2-3.
  The version is selected by level for every roster. All three reuse the
  meadow player layout and packet length. Including the four-byte CRC,
  the complete binary state
  takes 67 bytes for two players and 96 for six, before transport framing.
  Nine header bytes carry the armed, ready and pending release masks, six
  4-bit net timers and three letters. Each letter uses three high bits for
  position and five low bits for remaining flight ticks.
- The post office camera is fixed. In 2-2, SJ v4 reuses its two bytes for
  the launched seat mask and lit pad mask. In 2-3, SJ v5 uses the same
  bytes for the exchange stage (`swap`) and `round`, respectively. The
  model derives targets and stops from the roster and crossing state.
  In 2-4, bit 5 (`0x20`) of `flags` selects parcel transport.
  The nine letter-phase bytes then hold a reserved zero, the ready mask,
  two bytes of horizontal position, leg, mode, gate, drops and a final
  reserved zero. The runtime derives routes, owners, pairs and bars from
  the model. The packet contains no independent copy of those tables.
- SJ v8 covers the three sections of 3-1 and 3-3. Header byte 27 (zero-based)
  selects section 1–3. Byte 28 marks the one-time hoist on entry, so a
  retry keeps the same order without replaying the transfer. The camera
  bytes hold the step within this section.
  The decoder checks elapsed distance against the completed sections plus
  the current step and accepts a win only at the end of section 3. The
  section and controller seat determine horizontal position. Ten bytes per seat store
  vertical position and velocity, held keys and jump queue, facing,
  lean, charge, remaining flight and two launch-time neighbor masks.
  The header also stores crash masks and pending departure. The body is
  still 63 bytes for two players or 92 for six. All SJ versions use
  flag bits 6 and 7 for 3-3 and 3-1 respectively. Snapshot transport protocol 6
  carries the complete 16-bit progress field in frames and receipts.
- SJ v9 uses the same size and section byte for 3-2 and 3-4. In 3-2
  bytes 28 and 29 carry the swinging lamp flag and tilted hat mask.
  In 3-4 byte 28 carries the one-based hanging seat (bits 0–2, zero
  for none), hook used (bit 3) and relaunch phase (bit 4). Byte 29
  counts down that phase. The decoder rejects inconsistent hook states.
  All formats use byte 6 bits 6 and 7 for the 3-2 and 3-4 marks.
  Update all simulators together to retain progress across chapters.
- A change of level or entry into parcel transport sends a complete
  state. Entering any 2-3 exchange or the 2-4 parcel phase advances the
  snapshot room's input epoch so a delayed net press cannot cause a leap.
  A mine checkpoint or retry also advances the input epoch. Guests never
  interpolate between sections.
- `load(packet)` validates the envelope and decodes into temporary storage.
  Select the same player count at both endpoints before calling the codec.
  Unknown roster sizes, out-of-range carriers and support cycles are rejected.
  A bad packet raises `ValueError` without replacing the world. A successful
  load preserves the local view and other rosters' progress and does not run physics.
- `smooth(previous, alpha)` returns native RGB565 bytes, width and height.
  It interpolates positions and camera on a temporary view for continuous
  motion within eight game ticks. Towers stay anchored to their bottom
  player. Nets, letters, switches and parcel state use the current snapshot.
  Support changes, takeoff, landing, bridge changes and retries select
  the current frame immediately. The same applies when a launch or lit
  switch mask, exchange stage or round, transport phase, parcel mode,
  leg or gate changes. Alpha must be between zero and one inclusive. One selects
  the current frame.
