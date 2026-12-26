# DELVE — a real-time rogue-lite dungeon crawler for the Amiga 1200 (AGA)

Art, sounds and font: [Kenney](https://kenney.nl) (CC0) — *Tiny Dungeon*, *RPG Audio*,
*Impact Sounds*, *Interface Sounds*, *Music Jingles*, *Kenney Fonts*.

## Play

```
make run          # builds, then boots FS-UAE (A1200, Kickstart 3.1) straight into the game
```

This needs the FS-UAE Flatpak (`net.fsuae.FS-UAE`). A Kickstart 3.1 A1200 ROM is used if it is
at `~/Documents/bios/amiga-os-310-a1200.rom` or given with `make run KICKSTART=/path/to/kick.rom`;
otherwise the game boots on FS-UAE's built-in AROS ROM.

| Action | Keyboard | Joystick (port 2) |
|---|---|---|
| Move | Arrows / WASD | Stick |
| Attack | Space / Ctrl / Return | Fire |
| Drink health potion | Q / E / Left Alt | Fire 2 |
| Swap weapon (standing on one) | tap Q / E / Left Alt | tap Fire 2 |
| Sell weapon (standing on one) | hold Q / E / Left Alt | hold Fire 2 |
| Pause | P | |
| Music on/off | M | |
| Quit | Esc | |

## The game

- **Floors** are a grid of flip-screen rooms (3×3 growing to 4×4). Entering a room
  with monsters slams the doors shut until every monster is dead. Find the trapdoor
  in the farthest room to go deeper.
- **Gets harder every floor**: monster HP +22% and damage +14% per floor, more monsters
  per room, nastier types unlock (rats & bats → spiders → ghosts that pass through walls,
  dagger-throwing bandits → fire crabs → cyclops → fireball warlocks). Red-tinted
  **champions** have double HP. Every 5th floor has a **boss** guarding the stairs.
  From floor 3, some chests are **mimics**.
- **Loot**: gold, health potions (belt of 9), vitality (+5 max HP), strength (+1 ATK),
  elixirs (heal + revive the whole party), shields (+1 armor) and 11 weapons, from
  dagger to flame sword, including spears with long reach and magic staffs that shoot.
  Weapons stay on the floor until you choose: stand on one in a cleared room and the
  status line compares it with yours (damage, speed, ranged or long reach; green = more
  damage over time, orange = less). Swapping leaves your old weapon in its place. While
  monsters are about, the button still drinks a potion. Treasure rooms hold a great chest.
  Barrels, stools and tables can be smashed, and sometimes hide a little gold.
- **Companions (up to 3)**: rescue them from captive rooms or hire them at camp.
  - **Bruni**, dwarf warrior: tough melee tank
  - **Lyra**, archer: arrows from range, keeps her distance
  - **Zolt**, wizard: slow but strong magic orbs
  - **Maeve**, cleric: heals whoever is most hurt
  They follow you in formation, pick their own targets, earn XP and level up. Fallen
  companions are knocked out until revived (rest at camp, or an elixir).
- **Camp** between floors: rest/revive, sharpen your weapon, reinforce armor, buy potions,
  train each companion, hire a new one. Prices scale with depth.
- You level up from kills too (+4 max HP, attack bonus, full heal).

- **High scores**: the best 8 runs are kept with your initials (500 points per floor cleared,
  100 per hero level gained, 10 per kill). Gold doesn't count, so spend it. Quitting a run
  counts too.

## Tech

- Bare-metal after a clean OS takeover (returns to AmigaDOS on quit).
- High scores go to `delve.scores` next to the executable. The game hands the machine back to
  AmigaDOS for a moment after a run to write and flush the file, then takes over again.
- AGA: 320×256 PAL, 8 bitplanes in rooms and 7 in menus (64 colours, each also in shadow
  and in the dark), 4× fetch mode (FMODE=3,
  DDFSTOP=$B8), 24-bit palette written by the copper.
- Rooms are autotiled in Tiny Dungeon's 3/4 style: stone-capped rock masses, brick
  faces with torches, banners and statue niches, arched doors, furniture.
- Lighting through the palette: colours 64-127 are a darker copy of 0-63, so
  setting the top bitplane shades any pixel. Wall shadows are baked into rooms, and every
  character casts a real-time drop shadow with one cheap single-plane blit.
- Torchlight: an eighth bitplane marks what no light reaches, and colours 128-255 are a
  dim, bluish copy of the rest. The plane has a buffer of its own, so sprites cost no more
  to draw and are lit or dark by themselves as they move. Wall torches, glowing lava, slime
  and runes are worked out when you enter a room, in two versions that flicker; the light
  around the hero takes one single-plane blit per frame, and none while standing still.
- Twelve themes, from sandstone halls to a golden temple, change every 2 floors by
  re-tinting only the wall/floor palette entries. They repeat from floor 25.
- 21 room layouts (pillar halls, inner chambers, zigzags, graveyards, banquets...). Each
  theme has three of its own that turn up more often.
- Every theme has its own scenery, drawn in `tools/scenery.py`: two wall ornaments, two props
  that block the way, and three floor details (cactus pots and mosaics, candles and grave
  slabs, mushrooms and moss, puddles and anchors, rails and ore...). It is painted into the
  background when you enter a room, so it costs nothing per frame. Four palette entries
  change with the theme; water, slime, lava and runes move by cycling three of them.
- Torch flames flicker by palette cycling; the HUD and menu panels use a per-scanline
  copper gradient; the playfield shakes on big hits (bitplane-pointer offset, with a
  copper reload so the HUD stays still).
- Fights leave their mark: splats, scorches and splinters stay on the floor until you go
  down a level, and bits fly and bounce when something is hit, killed or smashed. Orbs, frost
  bolts and fireballs light up the dark around them, with a flash where they hit. Crowded
  rooms get fewer bits and lights.
- Effects: hit sparks, death smoke, floating damage numbers, treasure twinkles, walk
  bounce, attack lunge, visible held weapons, white hit flashes, red champions.
- Blitter cookie-cut sprites with dirty-rectangle restore, cropped to the rows that have
  pixels; blitter rect fills for the HUD. 50 FPS in normal play, about 39-44 with 10
  monsters and a full party in one room (FS-UAE's A1200, chip RAM only).
- Three screen buffers: a frame that takes slightly too long doesn't lose a whole refresh.
- Without fast RAM the code runs from the same memory as the display and the blitter, so
  the sprite loop (`bobs_draw`) is kept small enough for the 68020's instruction cache.
- Paula audio: channels 0-1 run a small music sequencer (synthesized pulse /
  triangle / saw / soft single-cycle waves, volume envelopes, lead vibrato) playing
  four original tracks: title, camp, the dungeon theme (transposed per biome) and a
  driving boss theme. Channels 2-3 play the Kenney sound effects and voice callouts
  ("Prepare yourself", "Fight!", "Level up", "Power up", "Game over").
  Songs are written as note text in `tools/convert.py`; `make music` renders them to
  `build/music_preview.wav` so you can listen without the emulator.
- Animation: Tiny Dungeon sprites are single frames, so `tools/convert.py` generates
  6 extra frames per character and facing (two foot-lift walk frames, breathing,
  attack lean, two squash frames), with species-specific motion for bats (flap),
  ghosts (waver), slimes (squish) and spiders (skitter). Monsters rise out of the
  floor when they spawn and flatten before dissolving into smoke when killed. Melee
  swings sweep a 3-step arc using 8-direction weapon rotations, and magic projectiles
  pulse. 680 tiles in total, 120 of them scenery.

## Build

Needs `podman` (uses the `stefanreinauer/amiga-gcc` image), Python 3 + Pillow, and
`ffmpeg` (only if you re-convert sounds).

```
make            # -> hd/delve (the executable; hd/ is the emulated hard drive)
make autoplay   # test build: a bot plays the game, with an FPS counter
```

`tools/convert.py` (with the scenery in `tools/scenery.py`) turns `assets/` into `gen/assets.c` (palette, planar tiles + masks +
flash variants, font, samples). Balance tables are in `src/data.c`.

To run on a real A1200 or another emulator, copy `hd/delve` over and run it from the
Shell. It needs Kickstart 3.0+ and an AGA chipset, and uses about 1.2 MB of chip RAM.
