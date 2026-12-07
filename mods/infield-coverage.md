# Infield coverage (fix 1)

Who goes for the ball and who covers which base. Setting: `fix_infield_coverage`.

Everything under "What the game does" is read from the program (2026-12-07) and still to be
confirmed in a headless run. Work RAM is A5-relative (A5 = `$108000`).

## What the game does

**The fielders.** Nine object pointers at `$10437C`, in scoring order: pitcher, catcher, first,
second, third, shortstop, left, center, right. The ball's object is at `$104374`, the batter's at
`$1043A0`. An object's first long is its state: the routine it runs each frame. Giving a fielder a
job is storing a routine there.

**The jobs.** A table of routines (`$3336` for a player's side, `$338A` for the computer's; they
differ in the chase routines), indexed by a job number:

| Job | What the fielder does |
|---|---|
| 0 | Keeps what he was doing (stays at his position) |
| 1 | Chase: runs at the ball's landing point (`$100066`, `$10006A`, set when the ball is hit) |
| 2, 3, 4, 5 | Cover first, second, third, home: runs to the base (coordinates at `$1043E`) at his own speed; on arrival sets the base's bit in `$1000A1` and bit 0 of his `+$35` |
| `$11` | Stands where he is |
| `$14` | Waits 32 frames, then chases (the catcher) |
| 8 - `$10` | Each position's own waiting routine, between plays |

**The play.** When the ball is hit, `$2F16` takes the distance and the direction from home plate
to the landing point, and picks one of **ten fixed plays by the direction alone** (32 sectors;
the table at `$2F80`). A play is nine job numbers, one a fielder, given out by `$3306`. Then, on a
bunt (`$10009B` bit 2) or a ball that lands close to the plate, the catcher gets job `$14`.

| Ball toward | Chase | First | Second | Third | Home | Standing |
|---|---|---|---|---|---|---|
| Right side | 1B, RF | P | SS | 3B | C | 2B |
| Right-center | P, 2B, CF, RF | 1B | SS | 3B | C | |
| Just right of the middle | P, 2B, CF | 1B | SS | 3B | C | |
| The middle | P, SS, CF | 1B | 2B | 3B | C | |
| Left-center | P, SS, CF, LF | 1B | 2B | 3B | C | |
| Left side | 3B, LF | 1B | 2B | SS | C | P |
| Behind the plate (four plays) | C, and LF, 3B, 1B or RF | 1B (2B) | 2B (SS) | 3B (SS) | P | |

**The player's fielder.** `$3096` gives the fielder nearest the landing point to the player (or,
for the computer, its own chase routine), once, at the hit.

So the game does cover bases, and its plays are sound for a ball that stays in the infield. What
goes wrong:

1. **Depth is ignored.** The same play runs for a dribbler and for a drive to the wall. On a ball
   to the outfield up the middle the pitcher is a chaser, and being nearest at the hit he can be
   the player's fielder, all the way out.
2. **Jobs are given once.** A baseman sent to his bag stays there while the ball rolls past him;
   a chaser the ball got by keeps running at the landing point.
3. **Nobody is a cutoff or backs up a throw.** With several chasers and the rest on bags, there is
   no relay from the deep outfield and nobody behind a base.
4. **Runners are ignored.** The play is the same with the bases empty or loaded: no double play
   depth, and third is covered even when nobody can go there while a needed base goes short.
5. **A fielder is left standing**: the second baseman on a ball to the right side, the pitcher on
   one to the left.
6. **Bunts**: the catcher goes late; first and third don't charge.

## What it should do

Inputs, all in RAM already: the landing point and whether the ball is on the ground or in the air
(the ball's object: position `+$10`/`+$14`/`+$18`, speed `+$24`/`+$28`/`+$2C`), each fielder's
position and speed, the runners (`$1000B2`), the outs (game task `+$42`), the bunt flag.

Rules, in order:

1. **One fielder takes the ball**: whoever gets to it first, by distance over speed. The pitcher
   only inside the infield; the catcher only near the plate. On a fly ball to the outfield, the
   outfielder who can catch it; the next outfielder backs him up.
2. **First base is always covered** when the batter runs: the first baseman; the pitcher when the
   first baseman takes the ball or is drawn off; the second baseman on a bunt.
3. **Home is the catcher's.** If he takes the ball, the pitcher covers home (the game does this).
4. **Second and third** go to the nearest free infielder, bases a runner is forced to first:
   - ball on the right side: shortstop second, third baseman third
   - ball on the left side or to the pitcher: second baseman second; the shortstop takes third
     when the third baseman took the ball, else backs up
5. **A ball to the outfield**: the middle infielder on the ball's side goes out as the cutoff,
   on the line from the ball to the base the throw is for, about halfway; the other covers second.
   With a runner who can score, the first baseman is the cutoff for the throw home.
6. **Whoever is left backs up** the base the throw is going to, the pitcher first: behind first on
   an infield grounder with nobody on, behind third or home on an outfield hit with runners.
7. **Bunt**: first and third charge with the pitcher; second baseman to first, shortstop to second
   (to third with a runner on second, the third baseman holding).
8. **A steal**: the shortstop covers second, the third baseman third (what the game does now:
   to map).

The same rules as a table for the common cases:

| Ball | Takes it | First | Second | Third | Home | Cutoff | Backs up |
|---|---|---|---|---|---|---|---|
| Grounder to first | 1B | P | SS | 3B | C | | 2B, RF |
| Grounder to second | 2B | 1B | SS | 3B | C | | P, RF |
| Grounder to short | SS | 1B | 2B | 3B | C | | P, LF or CF |
| Grounder to third | 3B | 1B | 2B | SS | C | | P, LF |
| Back to the pitcher | P | 1B | SS | 3B | C | | 2B |
| Bunt | P, 1B or 3B | 2B | SS | 3B or SS | C | | |
| Single to left | LF | 1B | 2B | 3B | C | SS | P, CF |
| Single to center | CF | 1B | 2B or SS | 3B | C | SS or 2B | P, LF or RF |
| Single to right | RF | 1B | SS | 3B | C | 2B | P, CF |
| Deep, a runner scoring | nearest OF | - | the other middle infielder | 3B | C | middle infielder out, 1B in | P behind home |
| Pop-up behind the plate | C | 1B | 2B | 3B | P | | |

## How to build it

**Stage 1: the game's own jobs, chosen better.** A hook where `$2F16` hands out the play
(`$2F5C`): `mods/coverage_logic.c` (pure C, tested without the game) takes the inputs above and
returns nine job numbers, and the hook stores the routines as `$3306` would. No new routines; this
alone ends the pitcher's runs into the outfield, the baseman left standing and the empty first
base, and makes the play depend on depth and runners.

**Stage 2: jobs given again as the play changes.** The same rules run again when the ball lands,
gets past its chaser, or is picked up (the game re-deals jobs at those moments too: the callers of
`$3306` and `$32DC`). A baseman whose bag nobody is running to may then leave it for a ball rolling
by.

**Stage 3: new jobs.** Cutoff and backing up need a "run to this point and wait" job. The
cover-a-base routine (`$6B48`) already runs a fielder to a point (`+$48`/`+$4A`) and stops him;
to work out: entering it with our own point, without it marking a base as covered. Charging a
bunt is a chase with an earlier start.

**Fix 2 (choosing the fielder) sits on the same code**: `$3096` is where the player's fielder is
picked, and a switch gives the old one back the job these rules have for him.

## Checking it
- `mods/coverage_logic.c` against a table of made-up plays (`tests/`), as `tests/ach_test.c` does
  for the achievements.
- Headless: `--bot` games with the fix on and a log line per play (ball, jobs given); every play
  has a fielder on first, and the pitcher's furthest run stays inside the infield.
- With the fix off, the play script's frames match today's exactly.
