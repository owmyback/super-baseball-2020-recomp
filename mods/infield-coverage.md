# Infield coverage (fix 1)

Who goes for the ball and who covers which base. Setting: `fix_infield_coverage` (the menu's
*Fielding: Original / Improved*, and RecompLauncher's).

**Stages 1 and 2 are built** (2026-12-07): `coverage_logic.c` (the rules), `coverage.c` (the
game's side), `tests/coverage_test.c`. Stage 3 (cutoffs, backing up) is not.

"What the game does" was read from the program and then watched in headless games
(`--cover-log`). Work RAM is A5-relative (A5 = `$108000`).

## What the game does

**The field.** x to the right, y down the screen, `$100` a unit: home plate (`$700`, `$F00`),
first (`$900`, `$D00`), second (`$700`, `$B00`), third (`$500`, `$D00`), the mound (`$700`,
`$CF0`). The bases are `$2D4` apart. Places are signed: a long ball comes down past the top of
the field, at a negative y.

**The fielders.** Nine object pointers at `$10437C`, in scoring order: pitcher, catcher, first,
second, third, shortstop, left, center, right. The ball's object is at `$104374`, the batter's at
`$1043A0`. An object's first long is its state: the routine it runs each frame. Giving a fielder a
job is storing a routine there. `+$10`/`+$14` is his place.

**Orders.** The fielding side takes messages from a queue (eight words at `$104364`), each handled
by a routine from the table at `$2E34`: 1 sets the nine up from the lineup, 2 is a batted ball,
4 a pitch, 5 sends them back to their places, 10 gives the ball to the nearest fielder.

**The jobs.** A table of routines (`$3336` for a player's side, `$338A` for the computer's; they
differ in the chase routines), indexed by a job number:

| Job | What the fielder does |
|---|---|
| 0 | Keeps what he was doing (waits at his place) |
| 1 | Chase: runs to where the ball will first come down (`$100066`, `$10006A`, set at the hit), then, once it is down, at the ball itself |
| 2, 3, 4, 5 | Cover first, second, third, home: runs to the base at his own speed; on arrival sets the base's bit in `$1000A1` and bit 0 of his `+$35`, and takes throws there |
| `$11` | Stands where he is |
| `$14` | Waits 32 frames, then chases (the catcher) |
| 8 - `$10` | Each position's own waiting routine, between plays |

On a player's side every chaser runs by himself; when the ball is near one, the stick moves him
(and any other chaser as near). So the chasers are the fielders a player gets to play.

**The play.** When the ball is hit, message 2 (`$2F16`) takes the distance and the direction from
home plate to where the ball will first come down, and picks one of **ten fixed plays by the
direction alone**: 32 sectors of a full turn, counted from straight right, so 4 is the first-base
line, 8 is over second and 12 the third-base line (the table at `$2F80`). A play is nine job
numbers, one a fielder, given out by `$3306`. Then, on a bunt (`$10009B` bit 2) or a ball that
comes down within `$40` of the plate, the catcher gets job `$14`.

| Sectors | Ball toward | Chase | First | Second | Third | Home | Standing |
|---|---|---|---|---|---|---|---|
| 0 - 4 | The first-base line and the foul ground beyond | 1B, RF | P | SS | 3B | C | 2B |
| 5 - 6 | Right field | P, 2B, CF, RF | 1B | SS | 3B | C | |
| 7 | Just right of second | P, 2B, CF | 1B | SS | 3B | C | |
| 8 | Just left of second | P, SS, CF | 1B | 2B | 3B | C | |
| 9 - 10 | Left field | P, SS, CF, LF | 1B | 2B | 3B | C | |
| 11 - 15 | The third-base line and the foul ground beyond | 3B, LF | 1B | 2B | SS | C | P |
| 16 - 31 | Behind the plate (four plays) | C, and LF, 3B, 1B or RF | 1B (2B) | 2B (SS) | 3B (SS) | P | |

What goes wrong:

1. **Depth is ignored.** The same play runs for a dribbler and for a drive to the wall. On any
   ball between the lines the pitcher is a chaser: in four bot-played games he ran as far as
   `$8D5` from the plate, past where the center fielder stands (`$800`).
2. **The first and third basemen go only for a ball on their line.** Anywhere else they run to
   their bags and stay, even as a ground ball passes beside them.
3. **Jobs are given once.** A chaser the ball got by keeps running at it; a baseman stays on his
   bag, and picks a ball up only if it comes within `$18` of him.
4. **Nobody is a cutoff or backs up a throw.**
5. **Runners are ignored**: the play is the same with the bases empty or loaded.
6. **A fielder is left standing**: the second baseman on a ball to the first-base line, the
   pitcher on one to the third-base line.
7. **Bunts**: the catcher goes late; first and third don't charge.

## What it should do

The rules for the finished fix (stage 1 does those marked ✓):

1. ✓ **One fielder takes the ball**: whoever is nearest its path. The pitcher only inside the
   infield; the catcher only near the plate. An outfielder behind every ball; a second one for a
   ball between two.
2. ✓ **First base is always covered**: the first baseman; the pitcher when the first baseman
   goes for the ball; the second baseman on a bunt.
3. ✓ **Home is the catcher's.** If he goes for the ball behind the plate, the pitcher covers
   home (the game does this).
4. ✓ **Second and third** go to who is left: third to its baseman, else the shortstop; second to
   the middle infielder away from the ball.
5. **A ball to the outfield**: the middle infielder on the ball's side goes out as the cutoff,
   on the line from the ball to the base the throw is for, about halfway; the other covers second.
   With a runner who can score, the first baseman is the cutoff for the throw home. (Stage 1: the
   nearest infielder runs out toward the ball, as the game's middle infielders did.)
6. **Whoever is left backs up** the base the throw is going to, the pitcher first. (Stage 1: he
   stands.)
7. ✓ **Bunt**: pitcher, first and third charge (third holds with a runner on second or third; the
   catcher goes late, and stays with a runner on third); second baseman to first, shortstop to
   second.
8. **A steal**: the shortstop covers second, the third baseman third (what the game does now: to
   map).

## Stage 1, as built

**The rules** (`coverage_logic.c`, whole numbers only, no game needed):

- The ball's **path** runs from where it first comes down, on along its line from the plate: far
  for a ground ball (it was hit down, or comes down in front of the infielders), a little for a
  fly. A fielder's **reach** is his distance to that path.
- **Infield** (a ground ball, or a ball that comes down inside the infield): the infielder with
  the least reach goes, and any other the ball passes within `$60` of. The pitcher goes only for
  a slow roller, a ball that passes within `$60` of him, or a pop-up at the mound, and then a
  middle infielder goes too, behind him.
- **Over the infield**: the nearest infielder goes out toward the ball; the pitcher never.
- **Outfield**: the outfielder with the least reach, and the next if the ball is between them.
- **Bases** and **bunts**: rules 2, 3, 4 and 7 above.
- A ball that comes down **behind the plate** keeps the game's own play.

**In the game** (`coverage.c`): hooks at `$2F16` (the fielders' routines as they were) and at
`$2F60`, the instruction after the game's own play is given out. There the play is dealt again
from the game's own table of routines, and `$2F16` returns without its change to the catcher's
job. The setting is read at each batted ball, so the menu switches it during a game. Both sides
field by the same rules: the player's and the computer's.

**Checked:**
- `tests/coverage_test.c` (`ctest`): 20 made-up plays, each with the nine jobs it should give, and
  for every play one fielder on first and someone going for the ball.
- Four bot-played games (`--bot 7`, `11`, `23`, `31`, 90,000 frames each, 180 batted balls) with
  `--cover-fix --cover-log`: the pitcher's furthest from the plate is `$2E2` (the mound is at
  `$210`, the bases `$2D4`); without the fix `$7A4` to `$8D5`. First base is covered on every
  play. The games play on to the end of the run.
- `--verify` with the fix on: 22 million blocks, 0 mismatches, equal cycles.
- With the fix off the hooks change nothing: the same log and the same picture after 20,000
  frames with them in place, and a headless run without the options has no hooks at all.
- `tests/window_test.sh` switches *Fielding* to *Improved* in the menu and finds it in
  `settings.ini`.

**Not checked:** played by a person. The bot presses buttons at random, so these runs show who is
sent where, not how it feels to field. Pitchers are slow to first (about 210 frames from the
mound; the first baseman is on his bag in 8), which is the game's own speed for that job.

## Stage 2, as built: jobs change during the play

From the moment the batted ball is down (`$10009A` bit 7) until a fielder has it (`$1043E8`, the
fielder with the ball), checked once a frame:

- **The pitcher gives up** a ball that is out of the infield (`$480` from the plate) or `$180`
  further out than he is. He goes to cover first if nobody is, else back to his place: the game's
  own "back to my base, or my place" (`$6A5C`), which every chaser runs when another fielder has
  the ball.
- **A fielder on his base, or running to it, goes for the ball** when it is within `$C0` of him
  and slow (under 4 units a frame; fielders run 2 to 3.25), or within `$40` at any speed, and
  nobody already going is as near. The game itself picks a ball up only within `$18` of a
  fielder, which is how one could roll past a baseman's feet. He is sent as the game's message 10
  sends its nearest fielder (job `$13`, with his base's bit cleared), and the nearest fielder
  standing with nothing to do takes his base. The catcher stays home with a runner on third.

After a fielder has had the ball the rest of the play is throws, and nothing more is changed.
Hooks on the fielding side's other messages end the play for these rules.

**Checked:** ten more cases in `tests/coverage_test.c`; six bot-played games (120,000 frames each,
319 batted balls): 21 times a fielder left his base for the ball (the shortstop from third or
second 9 times, the catcher 5, the pitcher from a base he was covering 4), once the pitcher gave
a ball up; `--verify`, 0 mismatches. Each is a `stage 2:` line in `--cover-log`.

**Not checked:** by a person. On a player's side a fielder going for the ball waits for the stick
once he is near it, so the bot's games show who was sent, not that the ball was picked up sooner.

## Still to build

**Stage 3: cutoffs and backing up.** The job they need is in the game already: `$6A9C` runs a
fielder to the point in his `+$48`/`+$4A` at his own speed and, within `$10` of it, goes on to the
routine in his `+$20` (the game uses it to walk fielders back to their places, with `+$20` =
`$6A34`, standing). To decide first, in play: a thrown ball is caught by any fielder in its path
(fix 3), so a cutoff man on the line of a throw takes it whether the player wants him to or not.
Backing up a base (behind it, off the line) has no such cost.

**Fix 2 (choosing the fielder) sits on the same code**: message 10 (`$3096`) is where the nearest
fielder is given the ball, and on a player's side the chasers are who the stick moves.

## Trying it
- In the game: the menu, *Fielding: Improved*. Or `fix_infield_coverage = 1` in `settings.ini`,
  or RecompLauncher's *Fielding* setting.
- Headless: `--cover-fix` turns it on; `--cover-log` prints each batted ball (where it comes down,
  its speed, the runners), the jobs the game gave and the ones we gave, each fielder's change of
  routine during the play, and how far the pitcher and the corner infielders got from the plate.
