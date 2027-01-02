# SG-NightReader: changelog

Newest first. Every update raises the last number; the maintainer decides on major and minor versions.

## 1.2.0 - 2 January 2027

**Added**
- Books over Wi-Fi (W on the home screen, or Books > Upload): a web page to add EPUBs, one by one or as whole folders,
  from a phone or computer. It shows a QR code and a 6-digit code, and joins your Wi-Fi or makes its own.
- On that page: make, rename and move folders, move books, and delete empty folders. Loose books with the same name
  and a number are offered as a series, to put in one folder or in the one that is there already.
- It has its own icon, Upload, on the home screen. The address and the code stand out in bold on bright boxes, the code twice as big.
- Titles that are too long roll to their end and back: the selected book in lists, the grid and Recent, and the last
  book on the home screen.
- Your own order for a series (O in a folder, or Tab > Change order): pick up a book, move it, put it down. Tab sorts
  by name again. It survives moving or renaming the folder on the Cardputer.
- While typing, Aa and the Esc key give `~`.

**Changed**
- The README's overview shows the new screens.
- Books > Tips made room for Upload. The tips are still in Books > Main folder.
- The app grew from 488 KB to 1.1 MB: nearly all of it is the chip maker's Wi-Fi software. The page takes 13 KB.

**Upgrading from 1.1.1:** everything is kept.
**Tested:** in the simulator with the real server, in a browser at computer and phone size: adding, series, folders,
wrong codes, forbidden names, a full card, cut connections, and stopping during an upload; 60,000 random keys.
On the emulated chip, two uploads at once with memory set aside for Wi-Fi: 114 KB stayed free, and 158 KB while reading.
**On the device:** works on the maintainer's Cardputer ADV. Only the name Upload and the bold text on that screen came after that build.

## 1.1.1 - 27 December 2026

**Added**
- Key sounds, in Settings > Sound: a water droplet, a soft ting, or your own `.wav` (its first second). They play in
  the menus, while reading, both or not at all, with ten volume levels. On in the menus from the start.
- Built-in pictures: four scenes, one of them new (a bookshelf), in the colours of all six themes.
- A picture can be chosen for each preset theme too, in Settings > Theme > Picture. "Default" is the theme's own.

**Changed**
- Themes have names instead of colours: Argo (was Blue), Zen (Grey), Neo (Red) and Retro (Paper).
- The app grew by 51 KB: 6 KB for the scene, 20 KB for the two sounds, the rest for the sound driver and screens.

**Upgrading from 1.1.0:** settings, places and bookmarks are kept. Files on the card still use the old theme names.
**Tested:** works on the maintainer's Cardputer ADV, sound included. In the simulator, every new screen,
settings from 1.1.0, `.wav` files of 8 to 96 kHz, 8 to 24 bits, mono and stereo, broken ones refused, and 60,000
random keys with damaged settings and deleted sounds and pictures in between.
On the emulated chip, all but the sound driver; at least 160 KB of memory stayed free.

## 1.1.0 - 26 December 2026

The new interface: home screen, books folder with covers and categories, stats, and themes with backgrounds.
Everything is described under the test builds 1.0.1 and 1.0.2 below. Only the version number differs from 1.0.2.

**Upgrading from 1.0.0:** places and bookmarks are kept. The first start asks for your books folder.
**Tested:** works as expected on the maintainer's Cardputer ADV; in the simulator, an upgrade from 1.0.0 with a
place and a bookmark, and 8,000 random keys.

## 1.0.2 - 26 December 2026 (test build)

**Added**
- Theme, in place of the separate colour and picture settings. Presets Kookie (was Amber) and Pikuu (was Violet),
  Blue, Grey, Red and Paper, each with its own background; Picture, which shows it on the app, the page, both or
  neither; and Custom, with your own colours and picture.
- My pictures: `.jpg` and `.png` files picked from anywhere on the card, with a preview.
- The book at the top of the home screen can be selected (Up) and opened.

**Changed**
- Books and Settings show icons instead of lists, and settings change in a small window. New Books icon.
- C steps through whole themes, for the page and the menus together.
- The reading menu changes the text size directly.
- Soft text is a little stronger over a picture.
- Three grey scenes of about 3 KB each serve all six presets: they are coloured on the device. The app grew by 19 KB.
- Settings from 1.0.1 are carried over: its colours become a preset or the custom theme, and its picture is kept.

**Fixed:** `.png` backgrounds were shrunk to 160 x 120 first and looked blocky.

**Tested:** in the simulator, every new screen, upgrades from 1.0.1 with and without a picture, and 91,000 random
keys with damaged settings and a deleted picture folder in between. On the emulated chip, reading, themes and adding
pictures; at least 153 KB of memory stayed free.

**Not tested:** the device. Above all: how long a theme takes the first time, picture previews of large photos, and
page turns with a picture. What 1.0.1 left open is still open.

## 1.0.1 - 26 December 2026 (test build)

First step of the redesign: a new interface around the same reading engine.

**Added**
- Home screen, Recent (three books, pins, clear), Stats (totals, series, one book), Settings.
- A main books folder chosen on first start; adding, renaming and deleting folders; categories; moving books.
- Grid view with covers taken from the EPUBs, next to the list view.
- Separate page and menu colours, a Violet preset, and a background picture for home, menus or pages.

**Changed**
- Settings and stats are text files, `settings.txt` and `stats.txt`. 1.0.0's `settings.dat` is read once.
- Places and bookmarks keep their format. Progress from 1.0.0 is picked up when the books folder is chosen.
- `ui.c` is split into one file per group of screens.
- The keyboard driver knows Aa (capitals), and the arrow keys type their characters while naming a folder.

**Tested:** in the simulator, an upgrade from 1.0.0 data, every screen, moves and renames, 37,500 random keys
with damaged settings and a card emptied in between, and layout of nine made-up books at two text sizes. On the
emulated chip, covers, reading and background pictures; at least 160 KB of memory stayed free.

**Not tested:** the device. Above all: typing capitals, how long covers take, and page turns with a picture.

## 1.0.0 - 26 December 2026

First release.

**Changed:** renamed from NightReader to SG-NightReader. The startup screen reads its version from the build.
Nothing else differs from test build 2, and saved places and bookmarks are kept.
**Repository:** first commit, with the MIT licence, README and credits.
**Tested:** builds; reader run on the emulated chip.
**Not tested:** this exact build on the device.

# Before 1.0.0

Test builds, made under the name NightReader. Their old numbers are not part of the current versions.

## Test build 2 (was called 1.1) - 26 December 2026

**Problem:** test build 1 showed a black screen on the device.

**Changed**
- The light comes on first, at full brightness, before anything else starts.
- Startup steps are shown. After a crash, the next start shows the error and the step that failed.
- The backlight never goes below 33%; levels 1 to 4 dim the pixels instead. Default level is 6, was 3.
- If PWM setup fails, the light is simply switched on.
- Display transfers use polling, and memory protection is off, both as in the firmware known to work.

**Cause:** most likely the 7% starting light with dim text. Not proven, as the changes shipped together.

**Tested:** works on the device. Simulator, random keys, and two books on the emulated chip.

## Test build 1 (was called 1.0) - 26 December 2026

**Added:** first version. Ten brightness levels, four themes, four text sizes, a saved place and up to
50 bookmarks per book, jump by percentage or section, screen-off timer.

**Tested:** 20 books in the layout check with no text lost, 60,000 random key presses, damaged files.

**Not tested:** the device, where it failed. Do not use it.
