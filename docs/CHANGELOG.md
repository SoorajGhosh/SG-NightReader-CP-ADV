# SG-NightReader: changelog

Newest first. Every update raises the last number; the maintainer decides on major and minor versions.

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
