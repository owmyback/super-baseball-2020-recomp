# Achievements

2020 Super Baseball has no achievements of its own; these are ours. They are reported to
RecompLauncher (an `events` list, `achievements/sb2020.json`, written by
`build/sb2020 --achievements-json`), kept by the game in `achievements.txt` in your player
files, and listed in the menu (*Achievements*), where pop-ups can be turned off.

Only **games against the computer** count: one team yours, the other the computer's. Not two
players, and not the attract demo. The whole-game ones (No-Hit, Baseball Immortality, Penny
Pincher) need the game watched from its first pitch: a saved game restored at the start is fine,
one picked up later is not.

| # | Title | How | Points | |
|---|---|---|---|---|
| 1 | Take a Walk | Reach base on four balls | 5 | |
| 2 | Call an Ambulance | Reach base after being hit by a pitch | 5 | |
| 3 | Immaculate Inning | Strike out the side on nine pitches | 50 | |
| 4 | Perfect Inning | Retire the side on three pitches | 25 | |
| 5 | No-Hit | Pitch a whole game without allowing a hit | 25 | |
| 6 | Baseball Immortality | A perfect game: win, nobody reaches base | 50 | also 5, 10 |
| 7 | Touch 'Em All | A home run through the Home Run Zone | 10 | |
| 8 | I Am Speed | An inside-the-park home run | 25 | |
| 9 | Grand Salami | A grand slam through the Home Run Zone | 25 | also 7 |
| 10 | Shutout | Win without allowing a run | 10 | |
| 11 | Small Ball | A base hit with a bunt | 10 | |
| 12 | Turning Two | Turn a double play | 10 | |
| 13 | Turning Three | Turn a triple play | 25 | also 12 |
| 14 | Pennant Raisers | Win the pennant | 25 | progression |
| 15 | Ball Game Over! World Series Over! | Win the World Series | 50 | win; also 14 |
| 16 | Invincibles | Win the World Series without losing a game all season | 50 | also 15, 14 |
| 17 | Well Travelled | Win a game with every team (all 12) | 25 | |
| 18 | Penny Pincher | Win a game without buying an upgrade in it | 10 | |
| 19 | Whatever It Takes | Buy an upgrade | 5 | |
| 20 | Robbed | Take a home run away with a jumping catch at the Home Run Zone | 25 | |
| 21 | Larceny | Steal a base | 5 | bonus |
| 22 | Hit for the Cycle | A single, double, triple and home run by one batter in one game | 50 | bonus |
| 23 | Comeback Kids | Win after trailing by 5 runs or more | 25 | bonus |
| 24 | Free Baseball | Win in extra innings | 10 | bonus |
| 25 | Heavy Metal | Turn one of your players into a robot | 10 | bonus |

25 achievements, 565 points. "Also" are unlocked with it if you don't have them yet. Beaten (the
launcher's) is Pennant Raisers plus the World Series; Mastered is all but the five bonus ones.
Ids and event names never change once published: new ones go at the end.

The launcher's channel has no "earned before" for events, so each achievement is sent again the
first time it is earned in a session where the launcher is there, even if the game already had
it: one earned while playing without the launcher reaches it next time.

## How the game is watched

`src/achievements.c` hooks the game's own code where it records what happens on the field
(toolkit `ng_add_code_hook()`: a routine's start, or the instruction after a call), reads its
RAM, and turns both into events for the rules in `src/ach_logic.c` (pure C, tested by
`tests/ach_test.c` without the game). Work RAM is A5-relative ($108000).

| What | Where |
|---|---|
| A new game (the game task starts) | `$3946` |
| A saved game restored (demo scenes too) | `$3BE2`, after `jsr $c46a` |
| Pitch | `$41F6` |
| New batter, walk, strikeout, end of play, hit by pitch | `$2A86`, `$2AC8`, `$2B52`, `$2C1E`, `$2CC0`: the batting team's message queue |
| Side retired | `$51EA` (the third out's strikeout comes just after) |
| At-bat result in D0 (1 K, 2 out, 3-5 single-triple, 6 HR, 7 HBP, 8 walk) | `$A9D6` (unless the batter has one), `$A9FC`; from `$79CE` (the batter-runner reached a base) a 6 is an inside-the-park HR |
| Runs in D0 | `$EFA8`; from `$49B2`, a home run through the zone |
| Fielders' reward in D0 | `$E7C2`; from `$4608` a catch: $800, $1000 jumping (`$1000A7` bit 6), $1500 diving (bit 7) |
| Batters' reward in D0 | `$E7D8`; from `$7990` a runner safe at a base: the batter from `$7910` ($300 first, $500 second, $800 third, $3000 home) when the ball is live (`$10009A` bit 7); another runner $200 when he steals on the pitch, or from `$7918` ($300 second, $500 third, $800 home) when `$1000A6` bit 6 is set: the play went live, at contact or with a runner going (`$4434`), or a throw to the base (`$C9B4`). A stolen base: a runner, not the batter, safe while the batter hasn't run on that pitch (`$1000B2` bit 1, the batter-runner); the game's live-ball flags are the same for a hit and a steal |
| Upgrade bought (A4+$7E: 0-2 armor, 3 robot) | `$1764A`, after the money is taken; `$106D23` the buyer |
| Pennant | `$18F28` (first in the league's ranking) |
| Game over | `$106A`, the main state the game sets when it ends |
| A batted ball in flight (A4) | `$5B8E` |

RAM: the game task at `$1043C8` (+$40 strikes, +$41 balls, +$42 outs, +$43 half inning, +$44/+$45
visitors'/home runs); the teams at `$1043C0`/`$1043C4` (+$35 bit 7 the computer's, +$48 team
0-11, +$4E plate appearances); the batter at `$1043A0`; `$1000A2` (bit 0 demo, bit 3 restoring,
bit 4 World Series, bit 7 two players); `$10009B` bit 2 a bunt; the bases at `$1000B2` (bits 2, 4,
6 a runner on first, second, third; bits 1, 3, 5, 7 one running from home, first, second, third); the league at `$105BA8` (games played, 6x6), `$105BCC` (won/lost, BCD),
`$105BD9` (2: World Series), `$105BDB` (your team in it).

**Robbed**: the field's tiles (`$68C40`, kinds at `$7B260`, read as `$BEFC` does) mark the Home
Run Zone (kind $12) beyond center field; the game scores a home run when the ball is over it at a
height of 256 or more (`$5F4A`). At a jumping catch, the ball's last free flight is played on
with the game's own physics (gravity, drag and lift as `$5B8E` applies them) to see whether it
would have done that. In the attract demo this calls all four Home Run Zone homers from the
ball's first frame in the air, and all three jumping catches at the wall robberies; every other
flight, no.

Season: a league loss stays in the won/lost table and the season goes on; after the pennant the
World Series is one game, and losing it is game over (the next game starts a new season). So
Invincibles is the World Series won with no league losses in the table.

## Testing
- `build/sb2020_ach_test` (or `ctest`): the rules, fed made-up games; the channel's lines.
- Headless runs: `--ach-log` prints each event and unlock (`--ach-log-pitches` adds pitches and
  the Robbed prediction; `--ach-log-flight` every frame of the ball), `--ach-human 0|1` counts a
  side as yours (the demo, or the computer's purchases), `--ach-store FILE` keeps the unlocks.
- `tools/launcher_stand_in.py build/sb2020 ...` plays RecompLauncher's end of the channel and
  prints what the game sends.
- With `--bot SEED[:FROM]` (random buttons) and `--poke FRAME:ADDR=VAL` (`src/explore.c`) a game
  can be pushed to its end: `--poke 6100:10198B=11 --poke 6100:10198C=1E --poke 6100:10198A=2
  --poke 6100:101988=2` (bottom of the 9th, two out, two strikes, the visitors 30 up) after
  `--bot 7:3100 --input tests/play.txt`; set the games-played matrix to 3 everywhere but the
  current round's pairs and the season ends after it, with the pennant.
