# app_game

This component owns all four deterministic simulations. It only uses C library headers.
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
Levels 1 through 4 select the streams, wall, relay and windmill. Other values
fall back to the streams. Restart clears only this model instance.
Seats are zero-based. A key mask replaces held left, right and jump bits for one
seat. Invalid seats and unsupported bits are ignored. A rising jump edge queues
one leap. Pause clears pending input and freezes stepping until resumed. A new
start clears all world, input and celebration state.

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
