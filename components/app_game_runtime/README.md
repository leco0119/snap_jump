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
The Host TCP codec and hot reload do not carry factory progress.
Only finishing the third section completes a mine level. Peers compare the
completion mask alongside the replay hash, which excludes history. The Engine
serializes callbacks on one loop through shutdown. Do not call
from an ISR or retain a borrowed callback argument. Initialization uses built-in
sprites and returns zero on success. The renderer borrows a framebuffer for one drawing
pass and returns -1 on invalid geometry or a display error. The engine counts
busy frames as skipped and these frames cannot acknowledge touches. State JSON
returns the byte length excluding NUL or -1 for insufficient or invalid output
storage. The caller supplies capacity including NUL. No independent deadlines
are added to the Engine callbacks.

## Wireless board pair

Public builds link `radio_off.c` and run locally. For encrypted ESP-NOW unicast
on channel 6, copy the project root's `radio_pair.example.h` to the ignored
`radio_pair.local.h`. Replace both example addresses with the unique factory
MACs of boards A and B. Build and install the **same private image** on both
devices. Only paired builds link `radio.c`. The component generates a random
16-byte local master key in the CMake build directory and reuses it on incremental
builds. A fresh build directory creates a new key. Keep the generated header and
firmware private. Other boards and boards with a failed radio startup retain
local controls. The driver uses RAM configuration without joining an access point.
It owns a single ESP-NOW instance and a 16-packet queue in external RAM.
Wi-Fi callbacks queue copies. Only the game loop consumes them and owns session
state. Shutdown releases the radio and its owned services.

The first valid release of the title button assigns the host (seat 1).
Either radio can win. The title clock owner waits 90 ms for repeated launch
requests, using the age of the original release and an estimated half RTT.
Estimates within 4 ms favor board A. A new term transfers authority and
invalidates old inputs. A grant repeats until a new owner snapshot arrives.
An unlinked launch allows 380 ms for discovery before opening the local picker.
Return to the title from the shared picker to run another election.

The host advances the game and sends a full, pointer-free world per tick. Seat 2
checks the frame format, boot identity, sequence and world hash before using
its local seat for drawing and hints. This protocol assumes identical native
builds. The guest sends on a key change and repeats its eight most recent input
transitions in heartbeats. The host applies each transition once per input epoch.
New rooms, retries, pause transitions and reconnects invalidate stale input.
A missed return path or silence for 220 ms freezes play and cancels held controls.
Joining an assisted or larger host room starts a two-player round in that room.

In a linked game the host can end the round from Pause. Confirmation replaces
the room with a fresh paused world in a new input epoch. Both screens then
show the level grid, including after a guest reconnect. The host selects the
next room. Both boards can leave for solo play. Win → level select enters the
same grid directly. Browsing levels from Pause mirrors the grid on both boards
and is reversible. Only the host can commit a selection.
The shared grid is carried in the existing menu byte of every host snapshot.
Completion marks survive a round change and stay in RAM until reboot.

The `sj_link` log reports received packets on the host and checked snapshots on
the guest. `node` is the physical radio index. On the title `seat` is the provisional
clock role. `sync` reports sample count, mean difference in hundredths of an animation
step and peak difference between age-adjusted submitted frames. A replay tap may
reset the phase between samples. This estimate excludes physical LCD scanout.
`bad` counts failed world validation, `gaps` counts sequence gaps and
`stalls` counts transitions to the waiting screen. `rtt_us` gives mean and peak
round trip excluding peer processing time. `local_us` and `remote_us` give
sample count, mean and peak from a touch mask change to the corresponding
successful EndDrawing. The guest waits for an authoritative snapshot before
counting a local sample. Remote samples include a radio return hop and subtract
the wait between drawing and sending the acknowledgement. Changes superseded
before the acknowledgement can be omitted. Neither metric covers physical touch
sampling or display scanout.

Run `python tools/sim/check_board_pair.py --output .codex-runs/pair` from the
game root with a C compiler on PATH and Pillow for optional captures.
The test replaces radio, clocks and display with deterministic fixtures. It
checks both views of all 16 rooms, a co-op delivery, failures, reconnects,
canceling or confirming an end, stale input and starting again from the grid.
Its synthetic clock test checks the measurement calculation only.

## Host actions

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
| 161 / 162 | Local display only. Brief / walkthrough mine cues. No change to game hash, progress or snapshots. |
| 163 / 164 | Enable the local native console / forget cancelled contacts, including pending menu taps. |
| 165 | Select the intermediate clue tier. 161 selects the objective and 162 the detailed tier. |
| 166 / 167 | Reserved. Older controllers' layout requests are ignored. |
| 168 | Toggle local sound. |
| 169 | Open the native title on a fresh single-console Host before enabling touch. Headless gameplay replays can start directly in 1-1. |

The title screen uses the meadow's hills, clouds, windmill, turf and flowers.
The two hats and bell come from the same SVGs as the in-game sprites, drawn
at 1.5×. The [title study](../../docs/concepts/title.html) supplies the hand
lettering and the two 336-step jump paths. After changing a character or bell,
run `node tools/art/bake.cjs` for the world and `node tools/art/bake_title.cjs`
for the title (Playwright and Edge on Windows). Importing the world art in the
title script never rewrites `private/art.inc`. The native renderer handles
the scene, pressure plate, spark timing, hit targets and linked status.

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
Device builds register four embedded effects and release their audio handles at shutdown.
Audio initialization failure leaves the console usable and silent.

The 480 px console is enabled on the device and by the single-player page.
The Engine owns its contact and page state inside the session. Pointer events
use raw framebuffer coordinates and two independent track IDs. Movement locks
on contact. Menu choices commit on release, and a slide off cancels the tap.
Pointer-only switching keeps charged nets until the original owner takes
control again. Pause cancels all nets. The optional `ui` diagnostic exposes
the page, hint tier, fixed `layout` value `corners`, sound state and preserved net mask.
Both upper jump pads map to one jump action. They cover the outer 144 pixels
on each side from row 0 through 239. The two 118 × 128 direction pads start
at row 352, leaving a gap below the jump zones. Each contact retains its
original pad for highlighting. Releasing the last jump contact ends the hold.
Native controls and options are local. The TCP controller retains its own
per-seat input layer and does not send menu events to peers.

## Post office diagnostics

For levels 5–8 the state JSON includes `mail`. Pad numbers are one-based,
with zero for no pad. Seats and legs are zero-based. The controller adds
one to a seat to display the hat number. For the rules behind each value,
see [app_game](../app_game/README.md#post-office).

- `owners` maps A–F to seats. `pad` records each player's current assigned
  pad when still. `start`, `end`, `pos` and `flight` describe each of
  three letter slots. `net` contains six charge counters in simulation
  ticks. `armed` and `release` are seat masks.
- In 2-2 with 2–3 players, `spring` selects the current launch pad or zero. `launched` is
  a seat mask and `seals` marks lit pads A, C and E. `recoil` counts
  down the 12 rendered ticks of a short release on an occupied spring.
  It reuses the splash timer in SJ v4. Contact and input stay live.
  Three players also get `skip` (bits for A→C and C→E) and `dest`.
  With 4–6 players, `cross` is true, `spring` is zero and `seals` uses bits
  0, 2 and 5. `high` is undecided (0), red (1) or blue (2). `high_net` is
  a bit per letter, `soft` a bit per recoiling seat. `dest` lists the next
  destination for each letter, 7 for stamping or 0 when unavailable.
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
  While a knot is selectable, `mail.reel` identifies the zero-based
  `base` and `top` (equal for solo), centre `x` and knot height `y` in pixels,
  aimed `side` and selected `gear` (0 unset, 1 short, 2 long). For six
  players this can appear before `box`. During the return, `box.gear` and
  `box.clock` report the current selection and rail phase in simulation ticks.
  `box.x` and `box.bar` use whole pixels. `leg` and `legs` give the
  current index and total. `mode` is waiting (0), carried (1), airborne
  (2), dropped (3), delivered (4), hooked (5), boarding (6) or settling (7).
  In mode 7 the rider has landed on the original carrier and `box.x` holds
  the fixed landing mark while the pair brakes.
  `gate` marks a confirmed far-side catch and
  `drops` counts drops up to 255. `base` and `top` identify the current
  pair. `next_base` and `next_top` are -1 on the last leg.
  `rail_left`, `rail_right` and `hook` locate the stops and carriage in
  pixels. `dir` is -1 outbound or +1 on the return pass. `landing` predicts
  the rider's x at shoulder height. All five read zero with no active rail.
  `swing` holds the direction at release while the rider falls. It can differ
  from `dir` after a turn. `run` counts consecutive strides towards
  `run_need`. Braking after a full run is fine. Reversing cancels it.
- In 3-1, `mine.rail` marks the seats approaching or on a weight rail.
  `mine.rock & mine.rail` identifies riders who jumped through a required hold.
  `rail_to` marks the following seat, if any. On a failed hold `rail_lost`
  marks that seat after 12 retry ticks. All three rail masks are derived
  from the current section, timing and collision flags.
- `factory.stacked` marks riders on a teammate above a direct-contact pedal
  in 4-1, 4-2 and 4-4. It excludes the people whose boots touch the pedal.
- In 4-2, `factory.cleared` reports upper seats across the far lip of the
  first gap in the current direction. Walking back clears the bit. Dispatch
  still uses `held` and `team` alone. Top-level `cleared` tracks level wins.
- In 4-4, `factory.waiting` marks hats over the lower left landing in
  stages 2–5. Leaving the bank removes the hat before a successful landing
  adds weight. `flags & 1` marks the open floor due to lost clutch pressure.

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
- In both meadow layouts the two-byte camera field also stores the opening
  assignment in bits 9–14. Bit 15 selects a fixed-screen puzzle and the low
  nine bits then hold its stage instead of a camera position. The opening
  bell, crossing and upper fields are reused for phase, travel and timer.
  In 1-3 only, byte 29 stores the drive in bits 0–1 (1 shore, 2 boat)
  and the bell in bits 2–3 (1 gold winch, 2 teal balance). Zero means
  pending. At midstream, phase 2 allows a new choice, including after a
  simultaneous hit. Phase 3 holds the choice while the crew lands.
  In stage 2 the same timer drives the sliding rings or the unfolding
  and pitch of the deck. On the teal route, phase 3 at travel 84 puts
  the branch above the log. Only then can a rider stand on its tip
  (`SJ_STAIR`). The charge byte counts 0–12 steps of the landing impulse,
  decrementing on odd ticks. A player's takeoff value of 1 marks the bow
  jumper, and 2 marks an assisted launch from the stern. The crew,
  branch contacts, landing impulse and bell survive a reconnect. A change
  of stage, assignment, drive, bell, boarding mask or mechanism phase
  displays the new frame immediately. This also applies when the branch
  appears or clears and when the launch window opens or expires.
  In 1-4 the opening uses byte 29 for the original crew. The lift clears
  that byte. On the roof it holds the one-based airborne hat only in
  phase 1. The timer preserves the wind direction through flight, and
  travel counts the glide or the missed catch animation. The decoder
  rejects unknown or grounded carriers. A gust reversal, catch or miss
  displays the new frame immediately.
  Update all Hosts in a room together.
- SJ v3 covers 2-1. SJ v4 covers 2-2 and 2-4. SJ v5 covers only 2-3.
  The version is selected by level for every roster. All three reuse the
  meadow player layout and packet length. Including the four-byte CRC,
  the complete binary state
  takes 67 bytes for two players and 96 for six, before transport framing.
  Nine header bytes carry the armed, ready and pending release masks, six
  4-bit net timers and three letters. Each letter uses three high bits for
  position and five low bits for remaining flight ticks.
- The post office camera is fixed. In 2-2, SJ v4 reuses its two bytes for
  the launched seat mask and lit pad mask. The upper two bits of the
  latter store skipped stations (3 players) or the high letter (4–6).
  In 2-3, SJ v5 uses the same
  bytes for the exchange stage (`swap`) and `round`, respectively, in
  bits 0–1. Byte 11 bits 2–4 hold the one-based rescuer (zero until a
  catch). Byte 11 bits 5–6 and byte 12 bits 2–7 hold the upper two and
  lower six bits of the remaining bounce duration. Bit 7 of byte 11 is
  reserved. The timer and rescuer cannot both be set. Both hosts need
  the updated decoder for a rescue. The model derives the letter's pose,
  targets and stops. A release, catch or miss immediately updates the
  picture. During the bounce the interpolated timer moves with the actors.
  In 2-4, bit 5 (`0x20`) of `flags` selects parcel transport.
  Byte 22 stores the rider's drift (0 idle, 1 left, 2 right), followed by
  the ready mask, two bytes of horizontal position, leg, mode, gate, drops
  and the runner's step count at byte 30. Both former spare bytes remain
  zero outside a detached flight. For 2 players the game tick drives
  the hook. For 3–6 players the camera bytes carry gear and local clock.
  Only the gear may be set before the last stamp, and only with six players.
  Use the updated build on all peers for the new parcel modes.
- SJ v8 covers 3-1. SJ v10 covers 3-3. A v8 receiver would put the new
  leader in the wrong position, so all 3-3 peers must upgrade together.
  Both layouts have the same size. Header byte 27 (zero-based)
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
  player. Nets, letters and switches use the current snapshot. A parcel
  follows its rider and a hooked rider follows the interpolated rail clock.
  Support changes, takeoff, landing, bridge changes and retries select
  the current frame immediately. The same applies when a launch or lit
  switch mask, exchange stage or round, transport phase, parcel mode,
  leg, gate, carriage direction or catch readiness changes.
  Alpha must be between zero and one inclusive. One selects
  the current frame.
