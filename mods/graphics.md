# Graphics

How the field and the players could look better than the original's 320x224 art. An outline:
nothing here is built, and the numbers marked "estimate" are not measured.

## What the picture is made of
From `docs/feasibility.md`, the renderer and screenshots of a scripted game (2026-12-07):

- **Sprite tiles.** The disc has 4 MB of them: about 32,000 tiles of 16x16 pixels, each pixel one
  of 15 colours or clear. The field, the players, the ball, the wall and most panels are sprites
  built from these tiles. The small text is the fix layer: 8x8 tiles over everything.
- **Two views of the field.** Batting: the field drawn in perspective (green with a grid, orange
  dirt, the plate), the batter about 100 pixels tall, the pitcher beyond. Fielding: the field from
  above, flat colours, the wall, the zones with their lettering, and players about 30 pixels tall,
  smaller still when far (shrunk by the hardware).
- **Colours come from palettes, and the game changes them.** A team's uniform is one set of player
  tiles drawn with that team's palette. The zones on the field flash by changing palette entries
  (the same tiles seen yellow, red and orange in three frames of one play).
- **The renderer is ours** (`src/render.c`): it draws each frame from the sprite list at 1x to 4x
  and takes every tile's pixels from one place (`ng_video_gfx()`), which is where other art can be
  given to it. A shrunk sprite is already scaled whole instead of losing lines.

## What that means for new art
- **Replace tiles, not objects.** The game says which tile goes where; a replacement for tile N
  shows wherever the game draws N, in every view, animation and shrink, with no change to the game.
- **Keep it indexed.** A replacement that stores colour numbers, not colours, is recoloured by the
  game's palettes like the original: twelve teams from one set of player art, and flashing zones.
  Full-colour replacements would need one copy per palette and would stop flashing.
- **Indexed art has hard edges.** Fifteen flat colours can't hold a soft edge or shading. To
  design: a pixel that mixes two colour numbers by an amount (soft edges and shading that still
  follow the palette). Until then, replacements are sharper pixel art, not painted art.
- **Nothing made from the disc's art is shared.** A pack in this repository or anywhere else is
  drawn from scratch. Anything computed from the player's own disc is made on their PC and stays
  there, as the build is.

## Four ways, cheapest first

### 1. The renderer alone (no new art)
- Shadows and the batter's box outlines are shown every other frame to pass for see-through
  (`docs/ROADMAP.md`, phase 5). The renderer knows which sprites they are, so it can draw them
  every frame at half strength.
- A scale above 4x for 4K displays (see "Size").

Small, and worth having whatever else is done.

### 2. Upscaling on the player's PC
At setup, an upscaler (xBRZ-style, or a pixel-art model) runs over the player's own tiles and the
result is kept beside the build. Tiles upscaled one at a time show seams, so whole pictures are
assembled first (each player frame, each stretch of field), upscaled, and cut back into tiles.

Quick and even across the whole game, and it needs no artist. It looks like smoothed pixel art,
not new art: a stopgap, and a setting of its own.

### 3. A redrawn pack
Original art at the larger size, loaded by tile number. In order of gain for the work:

1. **The field.** It is geometry: flat greens, a perspective grid, orange dirt, white lines, the
   wall, the zones and their lettering. It can be drawn from its shapes at any size, as one picture
   per view, then cut into tiles (the fielding view by the game's own map of the field,
   `$68C40`). It is most of the
   screen in both views.
2. **Panels and text.** The score box, the count, the batter's and pitcher's panels: new tiles,
   or panels drawn by the runtime with a real font from the game's own numbers (the RAM is mapped
   for the achievements already).
3. **The players.** The cost is here: the batter and pitcher at batting size, fielders and
   runners from above, in every frame of every move, for people and for robots. The practical way
   to keep them consistent is to model each player type once in 3D, pose it to each frame, and
   render the frames as sprites. That needs an artist; the tools around it (below) do not.

### 4. 3D in the game itself
Models drawn live in place of the sprites. The field could be done (objects have a place in the
game's own coordinates), but players need every state of the game's animation mapped to a 3D one.
That is the art and animation of a new game. Not planned.

## What has to be built
1. **Frame dump** (`tools/`, headless): every different assembled sprite seen in play (a player's
   frame, a panel, a stretch of field), as a picture with the tile numbers it is made of. It tells
   an artist what there is to draw and how many frames (not counted yet), and it is what option 2
   upscales. Its output is the game's art: for the player's own use, never committed.
2. **Pack format**: a folder of pictures and a list saying which tiles each picture replaces and
   at what size; indexed by default. Lives in the player's `mods` folder, opened from
   RecompLauncher by an *Open Mods Folder* action.
3. **Loader** in the renderer: where a tile's pixels are read, use the pack's when it has that
   tile. The original picture must still come out exactly with no pack (`tests/render_test.sh`).
4. **A setting**: *Graphics: Original / Upscaled / a pack by name*, in the launcher and the menu.

In-between frames (`src/motion.c`) match sprites by shape and place, not by pixels, so they work
unchanged.

## Size
4x (1280x896) is the renderer's limit today and suits 1080p and a Steam Deck. A 4K display shows
that picture scaled up again. If 4K matters, art is drawn for 8x (2560x1792, 128x128 a tile) and
the limit raised; the renderer takes 0.31 ms a frame at 4x, so about four times that at 8x
(estimate). **To decide before any art is drawn.**

## Order
1. The renderer's own fixes (way 1).
2. The frame dump and the loader, with a test pack of a few tiles.
3. The field, both views.
4. Panels and text.
5. Players: upscaled on the player's PC until a drawn set exists.

## Open
- 4x or 8x.
- The mixed-colour pixel format for soft edges.
- Who draws the players.
- New team names and colours belong with this (palettes are data), but are their own outline.
