# Design: driving, physics and readability

Status: approved to build ("run and implement without questions"). Numbers marked "start" are first values, to be tuned
against the tests and by playing.

## Intent
The game is hard to drive and hard to read. The player should see and hear when the
car is too fast for a corner, crashes should be rare and mild, and laps should be
longer. Only controls and physics matter; better graphics are not wanted.

## Goals
1. Too fast for a corner means running wide (understeer), and it can be saved.
2. A brake assist that brakes enough for every corner. The player still steers.
3. Without the assist, good technique gives faster laps.
4. Every corner is announced early enough to react.
5. Fewer obstacles, milder crashes.
6. Longer laps with corners that are distinct events.

Non-goals: better graphics, spins or oversteer, per-tyre simulation, assisted
steering. Anti-goals: warnings that disagree with the physics; an assist that is
the fastest way to drive; an assist that lets a normally steering player run off.

## Problems today (from the code, not from play; red car)
- Grass starts at |x| > 124, props hit at |x| >= 140; full steering moves about 10
  per tick. A hit halves speed and moves the car back to |x| = 128.
- Full steering lock takes 6 ticks (0.2 s).
- A lap is 3600 units (about 16 s flat out); segments last 1.1-1.9 s, transitions 0.28 s.
- Cornering push grows linearly with speed. `sliding` can trigger on corners the
  car still holds, and hard steering smokes on straights.
- Braking is 15 per tick (top speed to zero in about 1.1 s).
- Warning signs stand on curved rows, not ahead of the corner.

## Approaches
- **A. One grip limit per corner (chosen by the user).** One safe speed per car and
  sharpness drives handling, assist, warning, squeal and rivals. No tyre detail.
- **B. Retune current constants.** Least work, but no known safe speed, so assist
  and warnings would be guesswork.
- **C. Heading and tyre-slip simulation.** More realistic; harder on digital
  buttons, with an unmeasured RAM and speed risk.

## Design

### Grip model
- Each car has a safe speed for |curve| 1..6, interpolated through transitions.
  It follows safe speed proportional to grip over the square root of sharpness.
  Start, red car, km/h on the HUD: 6: 170, 5: 186, 4: 208, 3: 240, 2: 294,
  1: flat out (top 306). Better-grip cars are faster in corners.
- Outward push rises with speed squared. At the safe speed it uses about 75 % of
  steering authority (start), leaving room to correct. The player must still steer.
- Above the safe speed, available steering is capped and the car runs outward, more
  the further over. It also scrubs a little speed. Slowing down restores control.
- Nitro, slopes and draft need no special case: the limit uses actual speed.

### Controls and braking
- Steering builds more slowly at high speed (start: about 10 ticks to full lock at
  top speed, 6 at low speed) and centres in about 4, so taps make small corrections.
- Start: full lateral rate at top speed about 7 per tick, never less than corners
  at their safe speed require.
- Brake: start 8 per tick (top speed to zero in about 2 s).
- Braking hard reduces cornering grip by about 25 % (start). So the skill is: brake
  late in a straight line, release, turn. It cannot spin the car.
- Lifting off slows gently, as today.

### Brake assist
- Replaces the GEARS menu row: `ASSIST  ON / OFF`. Default ON.
- Gears are always automatic. Manual shifting, the shift light and the shift bonus
  are removed. R1 and L1 become unused.
- Looks ahead along the track. When needed it overrides the throttle and brakes,
  lighting the brake lights. It plans with gentler braking than the maximum
  (start 5 per tick) and aims below the safe speed (start 93 %). Those two margins
  are why a skilled unassisted driver is faster.
- Its own braking does not reduce cornering grip, so it cannot push the car wide.
- It never steers, never speeds up, and never weakens the player's own brake.
- It does not avoid cars, and it does not promise a save after running onto grass.

### Reading the corner
- **HUD warning**, shown before a corner that is not flat out: direction arrow and
  sharpness. Yellow while there is time; red blinking `BRAKE` when braking at full
  strength must start now (with a reaction margin, start 0.4 s). It shows with the
  assist on too. Built from existing sprites and font.
- **Roadside signs** move to the approach: up to three on the outside before each
  corner that needs braking, at a fixed spacing, so they work as braking markers.
- **Tyre squeal:** faint from about 85 % of grip, loud with smoke above 100 %.
  Smoke and squeal no longer come from steering angle alone. Grass dust stays.

### Obstacles and collisions
- Trees stand every 256 units instead of 64, and farther out (start: |x| = 210,
  from 158), with the car limit widened to suit. The pit side stays clear.
- Grass is the main penalty: it slows the car steadily and weakens steering.
- Hitting a tree or sign costs about 25 % of speed (start), not 50 %, and eases the
  car back instead of jumping it.
- Rear-ending a rival drops you to just under its speed, never losing more than
  about 25 %. Both cars are separated enough not to hit again at once.

### Tracks and race
- Lap length goes from 3600 to about 9600 units: roughly 45-55 s a lap.
- Each of the 4 tracks gets real straights, held corners and transitions about
  twice as long or more, keeping its character. A mix of flat-out bends, medium
  corners and at least two heavy braking corners per lap. A straight before each
  heavy corner leaves room for its warning.
- Default stays 3 laps. A tank still lasts about 2 laps; the pit keeps its length
  and sits at the end of the lap. Rival fuel and pit thresholds are rescaled.
- Rivals use the same safe speeds, brake before corners and differ by a skill
  margin. Without this, slowing would make the player uncompetitive. Catch-up
  help stays, but never lifts a rival above its corner limit.

## Constraints
- RV32I with no multiply or divide in hot loops; `src/` stays Studio-compatible;
  SDK files unchanged; `console.h` only in `render.c`.
- **RAM: 1132 B free.** Keep about 500 B spare. Removing manual gears frees some
  (amount not measured). More track segments cost RAM, so the track data may need
  a smaller format. If it still does not fit, stop and ask; do not silently drop a
  goal.
- Every frame stays at 30 FPS (worst today 30.9 of 33.3 ms).
- No new sprite assets unless unavoidable.
- `native/` must still build and behave the same.

## Done means
Logic tests are written before each physics change. Automated, on all 4 tracks
with all 4 cars, with no rivals:
- **Assisted driver** (throttle held, steering only, with a human-like reaction
  delay of about 0.2 s) completes laps without touching grass.
- **Skilled driver** (assist off, late braking) is at least 3 % faster per lap
  (start).
- **No-brake driver** (assist off, never brakes) runs wide at heavy corners.
- Each heavy corner's warning appears early enough to brake in time from top speed
  including nitro.

Also: `build.py`, `test_logic.py`, `check.py` (updated for the new lap length and
pit position) and `build_native.py` pass; `AGENTS.md` is updated.
Feel cannot be tested automatically: the user drives it and we tune.

## Left to the builder
Fixed-point formulas and tables, how look-ahead is computed, track data format,
exact layouts, HUD warning placement and sound parameters, final tuning values.
