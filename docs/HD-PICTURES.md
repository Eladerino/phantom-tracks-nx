# HD pictures

Graphics > HD pictures: Off (the default), xBR or HQx. Sharper pictures, made on the player's own machine from the
player's own ROM. Nothing is downloaded and the program carries no pictures.

## The game's own icons

The rail map's train and places, the items, hearts and rupees are sprites. With the setting on (xBR or HQx: both the same
here) the sprite shader draws them through Hyllian's xBR (`engine/third_party/ffcc_hd_sprite.glsl`, spliced into melonDS's
`2DSpriteFS.glsl`), for each pixel from the sprite's own texels.

- Needs the GPU renderer and Resolution 2x or more. At 1x, and with the Software renderer, nothing changes.
- Palettes, flips, turns, windows, blending, fades and the widescreen HUD work as before: they come before or after it.
- A pixel is still solid or not there. See-through texels keep a colour in the atlas; it never counts.
- Left as they are: sprites that show a display capture (the twelve 64x64 ones of a paused scene), a window's shape, and
  sprites with the DS's mosaic on.
- Backgrounds and text drawn on them are not sprites and do not change. The 3D's textures have their own setting
  (Texture filter).
- It costs the graphics card up to 21 texel reads for a sprite's pixel instead of one, on sprites only, and no memory.

`engine/tools/check_hd_sprites.cpp` checks it on a real GL driver with made-up sprites (how: at its top).

## The pictures in our menus

The emblem, the pointer, the speech bubble, the shop's rupee and the adventure menu's pieces are read from the ROM
(`rom_art.hpp`, `ph_adventure_art.cpp`, `st_showcase_art.cpp`), enlarged once on a thread of its own, and kept in
`hd-ui/made/` in the data folder (`engine/frontend/src/hd_pictures.hpp`). A file there says which ROM (its SHA-1), method
and version made it, and is made again when any of them changes or the file is damaged. Until a picture is ready, and if
one cannot be made, the DS's own is drawn and the log says so. It is a cache of the game's pictures: it stays on the
player's device, and the phone leaves it out of backups.

A player's own PNG in `hd-ui/` comes first, by name: `emblem-1` to `emblem-3`, `pointer`, `section-1`, `section-2`,
`bubble`, `rupee`, and the adventure menu's pieces as `piece_name()` in each game's art file has them (`boomerang.png`,
`hammer.png`, ...). On the phone: the launcher's settings, "HD pictures (.zip)". These are not used for the game's own
sprites.

## Not done

- No other upscaler. One that learned from pictures (an "AI" one) would need a model whose licence and training data
  allow shipping it in a GPL program, its size in the download, and its time and memory on a phone measured. It fits the
  menus' pictures (made once and kept), not the game's sprites, which change as they are drawn.
- The Switch: the setting is hidden there.
