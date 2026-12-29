# app_game

This component owns the deterministic grassland, post office and mine simulations.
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
through 8 select the post office. Level 11 selects the three sections of 3-3.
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
own feet. After 12 still ticks the long plate raises the step in 1-2, the
far plate opens the gate in 1-3, and both plates start the mill in 1-4.
Either full plate supports the span in 1-3. In 1-4 the high plate holds
the lower bridge and the far plate holds the upper bridge after the mill
starts. Losing support triggers a fall on that
tick. Water contact starts a 48-tick splash, then restarts the current level
for the entire team. A hash describes a level snapshot for replay comparison.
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
jump to pass. Each accepted pass reserves its destination for 18 ticks,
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
| 2-2 `SJ_MAIL_LINE` | One A–F letter. Launch the next pad's owner at A, C and E before sending. |
| 2-3 `SJ_MAIL` | Cross three times. Teams of two or three send A–D, then C–F after the first stamp. Larger teams send two A–F letters, or three for six players. |
| 2-4 `SJ_MAIL_RETURN` | Send one A–F letter per two players, rounded down. The last stamp starts a parcel relay from F toward A. |

After the final stamp in 2-1 through 2-3, `lift == SJ_LIFT` and the
`ready` mask marks players standing still on any pad. Hold that formation
for 12 ticks to win. The parcel relay has its own finish.

### Launches and seat exchanges

`sj_mail_spring(&game)` returns the current unlit launch pad (1, 3 or 5)
or zero. Releasing a full net here launches the next owner only if they are
directly on the sender's shoulders. The letter stays put. In
`mail.launched`, one bit per seat tracks the flight until landing.
The switch lights when the launched player's feet reach y ≤ 126 px
within 26 px horizontally of the midpoint between the two pads.
`mail.seals` stores completed switches in bits 0, 2 and 4. After the hit
open both nets again to pass the letter.

In 2-3, `mail.round` starts at 0 and advances on entry to each of three
crossings. The first starts when the first letter reaches B. The second
requires the first letter at D for 2–3 players, letters at F and D for
4–5 players, or letters at F, D and B for six players. Senders can release
together or at different times. Each letter waits at its stop until all
required letters have landed. The third crossing requires the final
letter at E and every earlier letter stamped.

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

| Mode | Transition |
| --- | --- |
| `SJ_BOX_WAIT` | Pick up when the assigned rider is on the grounded carrier within 40 px horizontally of the parcel. Start to the right of an uncleared bar. |
| `SJ_BOX_CARRY` | Move left with the rider. The carrier must stay grounded while the rider jumps. |
| `SJ_BOX_AIR` | Cross the bar center in the air at foot y ≤ 248 px and land back on the same carrier. |
| `SJ_BOX_DROP` | Remount at the drop site. A new landing is required. A cleared bar stays cleared. |
| `SJ_BOX_DONE` | After the final bar, the grounded carrier reaches x ≤ 69 px at A with the rider mounted. This wins immediately. |

`parcel.x` is the center in whole pixels. `leg` identifies the active
pair, `gate` records whether that leg's bar has been cleared and `drops`
saturates at 255. Hand off after the bar with the next grounded carrier
on the left, at most 58 px away. The receiving pair must already be
stacked to the right of their own bar. When the last two legs share a
rider (three or five players), the next carrier waits alone to the right
of their own bar. The handoff leaves the parcel there until the rider
jumps across.

Run `python components/app_game/tests/check_mail.py` from the project root
with the [Host dependencies](../../docs/development.md) for all five team sizes.

## Crazy Mine

Start with `sj_start(&game, 6, SJ_MINE)`. Any fresh key starts the train.
The track is shared. Each car follows its right neighbor by one beat.
A rider leans toward one adjacent car for six steps to prime that car's
spring. Early taps in the first eight ticks of the jump cue are buffered.
All cars withdraw jumping riders' weight before sampling their neighbors.
The launch locks the helper masks for 30 steps, even if a helper lets go.
A single press in the wrong direction can cause both a rock and roof impact.
Finish the whole tick before starting the shared 96-step retry.

Sections 1–3 have five, seven and nine obstacles. `sj_mine_length` returns
the obstacle count. `sj_mine_end` includes the approach, every car's
passage and the exit run. `sj_mine_offset` sums completed sections.
The next section begins on the very next step. A collision restores the
current checkpoint, clears controls and waits at step zero. An explicit
restart resets the whole ride. Only clearing section 3 awards a win.

`sj_mine_beat` writes the signed time to the current beat centre.
`sj_mine_action` supplies hints. Alternative valid assists work, including
two neighbors helping one rider. `sj_mine_obstacle` takes a one-based
section and a zero-based track index. `sj_mine_helpers` returns a mask of currently primed neighbors.
