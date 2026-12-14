# My Fuji-Canon

A Magic Lantern module for the Canon EOS 600D (firmware 1.0.2) that makes the
camera shoot in rolls, with Fujifilm's film simulations.

- **Load a roll** (a Fujifilm look and 36, 24 or 12 frames) from Magic
  Lantern's Shoot menu. The camera's picture style and white balance are set
  for that look, so the JPEGs Canon saves already have it: copy them straight
  off the card. ISO stays whatever you set.
- **The roll ends.** After the last frame the camera beeps twice and asks for a
  new roll.
- **Every photo is listed** in `FUJICAN.CSV` at the top of the card. It opens in
  Excel, Numbers or Google Sheets:

```
roll,frame,film,jpeg,raw,folder,taken
3,12,classicchrome,IMG_0123.JPG,IMG_0123.CR2,100CANON,2026-12-13 14:03:22
```

Photos taken with no roll loaded are listed with the film `none`.

## The looks

Provia, Velvia, Astia, Classic Chrome, Reala Ace, PRO Neg. Hi, PRO Neg. Std,
Classic Neg., Nostalgic Neg., Eterna, Eterna Bleach Bypass, Acros, Monochrome
and Sepia.

**Sepia needs one setup step.** In Canon's menu go to Picture Style →
User Def. 1 → Detail set, and set it to Monochrome with Toning effect:
Sepia. Magic Lantern can't set toning itself.

**Acros/Monochrome with a Ye, R or G filter:** set Filter effect in Canon's
Monochrome picture style. It applies to every black-and-white roll.

**About the look:** the JPEGs come from Canon's own picture engine with
settings chosen per look, the way a Fujifilm "recipe" works. That covers
contrast, saturation, colour tone, sharpness and white balance, but not grain
or colour tables, which need a darkroom of our own later. So keep the RAWs.
The settings are in `films[]` in `fujican/fujican.c`. They're starting
points made up by eye from Fujifilm's descriptions, not measured.

## Build it (no compiler needed)

1. Make a free GitHub account and a new repository, then upload this whole
   folder to it, including the hidden `.github` folder.
2. Open the repository's **Actions** tab. *Build fujican* runs on every
   upload, or press *Run workflow*.
3. When it shows a green tick, open the run and download **fujican-module**.
   Unzip it to get `fujican.mo`.

## Put it on the camera

1. Check the firmware: MENU → last settings tab → *Firmware Ver.* must say **1.0.2**.
2. Download `magiclantern.2025-06-20.600D.102.zip` from
   <https://builds.magiclantern.fm/600D.html>.
3. Format a card **in the camera**, then copy everything from the zip to the
   top of the card: `autoexec.bin`, `ML-SETUP.FIR` and the `ML` folder.
4. Copy `fujican.mo` into the card's `ML/modules/` folder.
5. Camera off, card in, camera on. MENU → *Firmware Ver.* → update. This only
   marks the camera to start Magic Lantern from the card. Restart the camera.
6. Press the trash button to open Magic Lantern's menu. In the **Modules**
   tab, load `fujican`, then restart the camera.

## Shoot

1. In Canon's menu set **Image quality** to **RAW+L**: the JPEG to use now,
   the RAW for later. Put the mode dial on **P, Tv, Av or M**, because the
   green auto modes ignore the picture style.
2. Trash button → **Shoot** tab → **Fuji-Canon** → choose *Look* and *Frames*,
   then **Load new roll**.
3. Shoot. *Fuji-Canon* in the menu shows how many frames are left.
4. On the computer, the photos are in `DCIM/100CANON/` and the list is
   `FUJICAN.CSV` at the top of the card.

The roll is remembered when you switch the camera off normally. If the
battery comes out while the camera is on, the frame count may be lost:
`FUJICAN.CSV` still has every photo.

## Remove it

- Delete `fujican.mo` from `ML/modules/` to remove only this module. Canon
  keeps the last look's settings until you change them in Canon's menu.
- Format the card in the camera to remove Magic Lantern from that card.
- To stop the camera looking for Magic Lantern at all, run *Firmware Ver.* →
  update again with the zip's `ML-SETUP.FIR` on the card, and choose to
  remove the boot flag.

## Licence

GPL-2.0-or-later (see `LICENSE`), the same as Magic Lantern, which this links against.
