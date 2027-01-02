# app_game

This component owns the deterministic grassland, post office, mine and factory simulations.
It only uses C library headers.
The caller supplies one non-null game value per session and serializes input, fixed
steps and read-only observation on one loop. No heap, callbacks, locks or timeouts
are involved. The value holds no resource handles and can be discarded directly.

```c
static sj_game_t game; /* storage owned by this example loop */
sj_start(&game, 2, SJ_MEADOW);
sj_keys(&game, 0, SJ_RIGHT);
sj_update(&game);
sj_keys(&game, 0, 0);
```

Start before using the value. A count outside 2 through 6 falls back to two.
Levels 1 through 4 select the streams, wall, relay and windmill. Levels 5
through 8 select the post office. Levels 9 through 12 select the four mine courses.
Levels 13 through 16 select the four factory floors.
Other values fall back to the streams.
Restart clears only this model instance.
Seats are zero-based. A key mask replaces held left, right and jump bits for one
seat. Invalid seats and unsupported bits are ignored. A rising jump edge queues
one leap, except when opening a net in the post office. Pause clears input
and freezes stepping, including flights. A new start clears all world, input
and celebration state.

One update advances 1/60 second. Player coordinates are fixed-point units of
1/16 pixel, anchored at the feet. World geometry and horizontal camera offset
are integer pixels. Support is a seat index or -1. Each mask bit corresponds to
one seat. See motion.c for 30 × 51 solid bodies, horizontal carrying, gravity
and landing order. The room logic reads the results after every step.
Each weight plate includes every rider whose stack rests on it. A jumping
player loses that weight immediately. Contact-only markers use each player's
own feet. After 12 still ticks the long plate raises the step in 1-2.
Both plates must hold together for 12 still ticks to open the gate in
1-3 or start the mill in 1-4.
Either full plate supports the span in 1-3. In 1-4 the high plate holds
the lower bridge and the far plate holds the upper bridge after the mill
starts. The upper landing registers arrivals only while powered. A rider
waiting on the fixed landing can be registered when power returns.
Losing support over the river triggers a fall on that tick. Water contact
starts a 48-tick splash, then restarts the current stage for the entire team.
An explicit restart returns to the opening stage and clears assignments.

`sj_meadow_t` holds the zero-based stage, original team mask, mechanism
phase, travel and timer. In 1-2 and 1-4 the flag opens a new room and
clears held input. In 1-3 the camera follows the cable to the dock. The
coordinate change in `relay_connect` preserves the crew's screen positions,
velocity, supports and held keys. Only water recovery respawns the crew.

The near-bank plate's centre of mass selects `rig` at the gate. Gold
powers the shore and teal powers the hull. The midstream bell sets `hook`.
The original crew operates the winch after ringing the gold bell. Each
operator controls one length of line. Passengers must catch the overhead
rings and land back on the boat in separate jumps. The teal bell instead
picks up the whole party. Weight acts at each stack's feet. With the keel
over the log, `sj_balance_fork` blocks horizontal motion below the top of
the branch. A shoulder jump gets a first rider across. The bow can hold
steady or land a jump to lift the stern. The impulse uses `charge` and
decays every second tick. The steady route has no timing requirement.
Only when everyone is on the bow can the log roll out from under the keel.

Both endings begin with `travel == SJ_STROKE` and take ownership of motion
in `relay_step`. Water recovery keeps the selected cable, bell and team.
Only the final docking condition publishes a win.

A hash describes a level snapshot for replay comparison.
Read the value between updates only. The adapter may select an active seat,
but physics, contacts, camera limits and progression belong to this component.

## Post Office

Start with `sj_start(&game, 2, SJ_FIRST_MAIL)`. `sj_is_mail(level)` identifies
levels 5–8. The public queries borrow an initialized model. Seats, letter
indices and parcel legs are zero-based. Pads A–F use numbers 1–6.

- `sj_mail_owner(&game, pad)` returns the current seat for a pad, or the
  roster count for an invalid pad number. It also maps covered pads, which
  cannot open nets. The seat order changes three times in 2-3.
- `sj_mail_pad(&game, seat)` returns the assigned pad if the player is
  stationary on the ground within 14 px of its center. It returns zero for
  invalid seats, other levels, covered pads, riders and any other position.
- `sj_mail_start` and `sj_mail_end` return the route endpoints for one
  letter, or zero for an unused letter, including during parcel transport.
  `mail.pos` stores zero for pending or unused, 1–6 for the current pad
  or flight origin and 7 for a completed stamp.

### Nets and handoffs

Press jump alone on the assigned pad to start a net. Hold still for 12
ticks to open it. Keep the destination net open and release the sender's
jump to pass. Each ordinary pass reserves its destination for 18 ticks,
even if the receiver leaves. All senders see the same occupancy before
arrivals. A failed pass requires a new hold and release. At the route's
last pad the release starts an 18-tick stamp. On multi-letter A–F routes
an arrival at C issues the next letter at A.

A direction folds the net. Jump with a direction, off the assigned pad or
from a shoulder to leap. During a swap or parcel transport, jump alone
also triggers a leap. On input loss use `sj_mail_cancel(&game, seat)` to
clear keys, queued jump, net and pending release without sending or
launching. Invalid seats and other levels are ignored.

| Level | Route and cooperation |
| --- | --- |
| 2-1 `SJ_FIRST_MAIL` | One letter per adjacent pair. Odd teams start with ABC. Five players use ABC and DE. |
| 2-2 `SJ_MAIL_LINE` | Two or three players relay one A–F letter. Four through six send from both ends and choose which letter flies high. |
| 2-3 `SJ_MAIL` | Cross three times. Teams of two or three send A–D, then C–F after the first stamp. Larger teams send two A–F letters, or three for six players. |
| 2-4 `SJ_MAIL_RETURN` | Send one A–F letter per two players, rounded down. The last stamp starts a parcel relay from F toward A. |

After the final stamp in 2-1 through 2-3, `lift == SJ_LIFT` and the
`ready` mask marks players standing still on any pad. Hold that formation
for 12 ticks to win. The parcel relay has its own finish.

### Launches and seat exchanges

For 2–3 players, `sj_mail_spring(&game)` returns the current unlit launch pad (1, 3 or 5)
or zero. Releasing a full net here launches the next owner only if they are
directly on the sender's shoulders. The letter stays put. In
`mail.launched`, one bit per seat tracks the flight until landing.
The switch lights when the launched player's feet reach y ≤ 126 px
within 26 px horizontally of the midpoint between the two pads.
`mail.seals` stores completed switches in bits 0, 2 and 4. After the hit
open both nets again to pass the letter.

For three players, an open far net at C or E can take a throw directly
from A or C when the near net is closed. The two bits of `mail.high`
record these skips at departure. Moving a net cannot redirect a flight.

For 4–6 players, [cross_mail.inc](cross_mail.inc) runs A and F independently.
`sj_mail_spring` returns zero. Bits 0, 2 and 5 of `seals` mark A, the centre
and F. The passenger who hits the centre switch sets `mail.high` to 1
(red from C) or 2 (blue from D). `sj_mail_high_net` checks the receiving
formation at the end of the 30-tick flight. A miss leaves that letter at
its launch pad. A retry requires a full high net. The other letter travels
on the ground via B or E with six players, directly to the end with four
or five. `sj_mail_destination` returns the next pad, 7 (stamp), or 0 when
no destination is available. Letter indices are zero-based.

In 2-3, `mail.round` starts at 0 and advances on entry to each of three
crossings. The first starts when the first letter reaches B. The second
requires the first letter at D for 2–3 players, letters at F and D for
4–5 players, or letters at F, D and B for six players. Senders can release
together or at different times. Each letter waits at its stop until all
required letters have landed. The third crossing requires the final
letter at E and every earlier letter stamped.

Before the second exchange, `sj_mail_express` identifies a winged letter
at C with D free. This is the first letter for 2–3 players and the second
for 4–6. If the receiver has no net, a deliberate full-net release starts
a 24-tick drop and two 72-tick rebounds. `mail.bounce` counts down the
remaining ticks. Only airborne C and D players can intercept a rebound,
with D winning a same-tick tie. A miss leaves the letter at C. A catch
parks it on D and records the one-based hat in `mail.rescuer`. On exchange
two, swap that player's assignment with the scheduled D player. Carry
the resulting order into exchange three. The table below gives the
ordinary schedule for a delivery into an open net.

`mail.swap` starts at 0. Each crossing sets it to 1 and folds all nets.
Letters remain in place. All players, including those keeping their pads,
must settle on the indicated pads. The stage then advances to 2 and nets
require a fresh press. The following pairs identify physical pads. For
example, BC exchanges the players currently assigned to B and C.

| Players | Round 1 | Round 2 | Round 3 |
| --- | --- | --- | --- |
| 2 | AB | CD | DE |
| 3 | AB | CD | EF |
| 4 | AB, CD | DE | CD, EF |
| 5 | AB, CD | BC, DE | CD, EF |
| 6 | AB, CD, EF | BC, DE | AB, CD, EF |

- `sj_mail_pairs(&game, round)` returns the left pad of each pair as
  a bit mask, with A in bit 0. Invalid rounds return 0.
- `sj_mail_stop(&game, letter)` gives the pad where the letter must wait
  for the next crossing, 7 if it must be stamped first, or 0 for no stop.
  During a crossing it reports the stops that triggered that round.
- `sj_mail_target(&game, seat)` gives one required pad per seat while
  crossing and 0 otherwise. Other pads with the same owner cannot satisfy
  the check. The first crossing uses the leftmost pads. Round two uses
  C–D for two, C–E for three, and the rightmost pads for larger teams.
  Round three uses D–E for two and the rightmost pads for all others.
  See the [seat assignments](../../docs/cloud-post-office.md#六个邮垫怎么分).

### Parcel relay

In 2-4 the last outbound stamp clears the letters and nets, sets
`mail.returning` and creates `mail.parcel`. The model in
[parcel.c](parcel.c) owns the leg order. `sj_parcel_legs(&game)` returns
1–3 for a valid roster. Pass a leg in `[0, legs)` to `sj_parcel_base`,
`sj_parcel_top` or `sj_parcel_bar` for the carrier seat, rider seat or bar
center x in pixels. An invalid leg yields `SJ_MAX` for a seat or zero for
the bar. The [route table](../../docs/cloud-post-office.md#2-4-邮局大忙日)
uses one-based hat numbers.

With at least three players, [reel.inc](reel.inc) selects a relief crew.
Read `sj_parcel_reel(&game)` only when its `visible` field is set.
`base` and `top` are zero-based, equal for a solo jumper. The crew
selects 1 (right, short) or 2 (left, long) by jumping into the knot above
that side. Zero parks the hook until a choice. Six players can prepare
the first rail once the last letter reaches C. The clock starts when
both the gear and parcel are available. The first release fixes the
throw. Each handoff clears the choice for the next crew.

| Mode | Transition |
| --- | --- |
| `SJ_BOX_WAIT` | Pick up when the assigned rider is on the grounded carrier within 40 px horizontally of the parcel. Start to the right of an uncleared bar. |
| `SJ_BOX_CARRY` | The rider can jump for the hook. The carrier must remain on the ground. |
| `SJ_BOX_BOARD` | Catch the hook on the right of the bar with horizontal separation ≤ 24 px and feet at y ≤ 218 px. Missing the hook and landing back on the same shoulder allows a fresh attempt. |
| `SJ_BOX_HOOK` | Feet stay at y = 204 px. A fresh jump releases the rider. Wait until both the hook and projected landing are left of the bar. |
| `SJ_BOX_AIR` | Before the latch, the released rider keeps the direction of the throw. The original carrier may wait under the green marker or intercept the rider on either pass. After the latch this mode also permits an ordinary jump. |
| `SJ_BOX_SETTLE` | On the original shoulder, keep both players left of the bar and the carrier within 30 px of the fixed landing. Stop for three still ticks with the carrier's direction released to lock the gate. |
| `SJ_BOX_DROP` | Remount at the parcel. A pending catch resets to the right of the bar. A confirmed catch stays cleared. |
| `SJ_BOX_DONE` | After the final bar, the grounded carrier reaches x ≤ 69 px at A with the rider mounted. This wins immediately. |

Call `sj_parcel_hook(&game)` for the active rail's endpoints, hook center,
direction (−1 left, +1 right) and projected shoulder landing in pixels.
It returns an inactive, zeroed result outside a pending bar. The clock moves
4 px per tick with a 12-tick wait at each bumper. While hanging, `landing`
predicts a release now. A red trajectory consumes a tap without detaching.
`aligned` holds the rail for a stationary carrier when the forecast crosses
no other hat. A fresh tap releases the rider. Moving restarts the rail.
After release, `swing` fixes direction. `run` drives the stride graphic only.
The catch requires landing on the assigned shoulder and braking at the marker. A normal 24-tick descent drifts 48 px for two players, 24 px
for larger groups and 18 px on the short third rail.

`parcel.x` is the center in whole pixels, fixed at impact while settling.
`leg` identifies the active pair, `gate` records whether that leg's bar has
been cleared and `drops` saturates at 255. Hand off after the bar with the
next grounded carrier
on the left, at most 58 px away. The receiving pair must already be
stacked to the right of their own bar. When the last two legs share a
rider (three or five players), the next carrier waits alone to the right
of their own bar. The handoff leaves the parcel there until the rider
jumps across.

Run `python components/app_game/tests/check_mail.py` from the project root
with the [Host dependencies](../../docs/development.md) for all five team sizes.
Use `python tools/sim/check_post_routes.py` to replay both directions over all
eleven rails and `python tools/sim/check_trolley_wire.py` for pause and restore.

## Crazy Mine

Use `SJ_FIRST_RIDE` for 3-1. A jump starts the train. Each rider jumps four times and stays grounded between the two stones and while the following cart clears the gap. `sj_mine_rail` identifies the seats on the weight rail. Use `sj_mine_route` and `sj_mine_tile` for course-specific distances and obstacles. A fresh tap on descent before supporting a following car buffers a jump on landing. Holding the first press cannot trigger a second jump.
Only this course accepts taps up to nine ticks before the visible cue.
The player still needs a fresh tap for every obstacle.

Use `SJ_HEADROOM` for 3-2. A swinging lamp affects at most one following
cart. In section 2 the train waits for seat 1 to prime seat 0's spring,
then for seat 0 to return the assist after landing. Both stops preserve
the waiting rider's jump tap. A fully primed pedal skips the stop. The third section
replaces that rock with a canopy that requires an unassisted jump.

For 3-3, start with `sj_start(&game, 6, SJ_MINE)`. Any fresh key starts the train.
The track is shared. Each car follows its right neighbor by one beat.
A rider leans toward one adjacent car for six steps to prime that car's
spring. The first cue opens as the front wheel reaches the brass strip,
one beat minus nine ticks before the stone. Early taps wait until 22 ticks before the centre.
At a tall rock the cart can wait up to seven more ticks for a charged
spring. A missing assist still launches a short jump and hits the rock.
All cars withdraw jumping riders' weight before sampling their neighbors.
The launch locks the helper masks until landing, even if a helper lets go.
An early jump can coast at the apex for up to seven ticks before descent.
A single press in the wrong direction can cause both a rock and roof impact.
Finish the whole tick before starting the shared 96-step retry.

In 3-3 the three tracks occupy three, three and nine car lengths.
The last track includes three empty lengths between the jumps. Each beat
lasts 102 ticks for two riders, plus six ticks per additional rider.
`sj_mine_route` returns the track length in car spacings, the last
step including approach and exit, and the sum of prior section durations.
The next section begins on the very next step. A collision restores the
current checkpoint, clears controls and waits at step zero. An explicit
restart resets the whole ride. Only clearing section 3 awards a win.

Seats stay bound to players. `sj_mine_seat(game, position)` walks the
train from right to left. 3-3 moves the tail to the front at each checkpoint.
`sj_mine_arrange` reconstructs the positions on restart and snapshot load.
Only a successful advance plays the hoist during the existing approach.

`sj_mine_beat` writes the signed time to the current beat centre.
`sj_mine_action` supplies hints. Alternative valid assists work, including
two neighbors helping one rider. `sj_mine_tile` takes a one-based
section and a zero-based track index. `sj_mine_helpers` returns a mask of currently primed neighbors.
`sj_mine_feedback` derives per-seat hints for the current beat. A green boost
requires a helper at takeoff. Charging a lever after launch cannot change
the flight or turn a late press into a successful assist.

Use `SJ_RUNAWAY` for 3-4. The clear downhill approach starts section 2.
Use the 3-3 tempo, subtracting six ticks per beat after each transfer.
The cue starts nine ticks after the previous beat centre. In section 3
the hook can catch one unassisted jump over a broken rail per attempt.
The jumper needs at least 32 pixels of clearance. No other cart may crash
on that tick. Track position and all flight times freeze for up to 240
ticks while a grounded neighbor primes a lever and the rider taps again.
The new arc locks on that tap. The team has 72 ticks to set up the next
pedals before movement resumes. A rescuer can hold the same direction through
all three lights. A timeout restores the checkpoint.

## Gear Factory

Start with `sj_start(&game, 6, SJ_FACTORY)`. The factory owns its camera
height and crate motion. `fg_forces` returns two seat masks for grounded
workers pressing toward the load. `fg_net` subtracts the number pushing
left from the number pushing right. `fg_required` drops by one after the
rear edge clears the crest. Net leftward effort at the flat-ground
threshold drives the load back until it reaches the foot of the ramp.
Each missing worker adds 20% of normal speed to the
downhill limit after 18 ticks of continuous shortage. Extra workers add
10% each uphill, capped at 120% of the normal 2 pixels per tick.
The signed remainder in hundredths of a pixel stays in the replay hash.
Both faces move touching players and their riders. Workers and the crate
use the same belt angle for rendering and ground contact. Recheck the
corners after takeoff and landing, when the body changes orientation.
Restoring enough force cancels the slide on that tick.

`sj_stacked_on_pad` follows a rider down to the actual supporting shoes on
a direct-contact switch. Use it for missing-footprint cues and practice
inputs. The brake in 4-3 and the passenger lifts still carry a whole tower.

See [Gear Factory](../../docs/gear-factory.md) for all four routes.

`SJ_SWITCH`, `SJ_BRAKE` and `SJ_FREIGHT` use the immutable dispatch table
in `works.c`. Only the current room updates `game->works`. The shared
motion pass queries the room for boundaries and foot contact. Switch
plates require direct contact. Brake bars count each rider above the
supporting boots. Both loads use `sj_pushers` and `sj_push_line` for
opposing forces and displacement. Practice reads the same state and
returns left, right and jump bits for each unselected seat.

Open shafts return `SJ_AIR`. The room checks the lava or wire height
after motion. Both roller rooms use `sj_touches_gear` with the same
center and radius as the artwork. Only contact triggers `sj_factory_hit`.
The `wet` mask identifies all seats hit that tick. `SJ_RETRY` freezes the
whole room for 48 ticks, then restores the start of the same level with
the current seat, team size and practice setting. A wrong delivery can
still be retried from the return chute without resetting the room.
