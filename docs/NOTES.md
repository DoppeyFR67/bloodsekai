# Developer notes
How Bloodsekai is built, started, measured and tried. The [front page](../README.md) is the tour; this is the workshop.

See the Mac on the Windows PC and use it with the PC's mouse and keyboard, in 4K at up to 240 pictures a second. Written in Blood (pinned to 0.0.23); one thin native file for each system.

**State, 26 December 2026, evening:** both sides work. On the PC it is a proper program: its own title bar, a tab for every screen of the Mac, an overview with live small pictures ("All screens"), an extra screen on request, whole screen, a choice of keyboard, an icon on the desktop. 4K at about 200 fps over the Wi-Fi with everything moving. **Not yet confirmed by hand:** the keys from the PC (Win+Space, Alt+Tab and so on; tested only as far as the tests go).

## On the Mac
    . ./env.sh; blood check && blood test
    blood build bloodsekai.serve.main -o build/bloodsekai
    build/bloodsekai pair      # once: makes ~/.config/bloodsekai/key
    build/bloodsekai allow     # once: Screen Recording and Accessibility, for the program that starts it
    build/bloodsekai serve     # words: 4k 1440p 1080p smooth hz=240 mbit=150 port=47910 own mac-keys local told

**Bloodsekai.app** (`app/build.sh` builds it, signs it and puts it into `~/Applications`) sits in the menu bar, runs `serve`, starts it again when it ends, and starts with the Mac (Start at Login in its menu). It has to be on the inner disk: nothing on an external one can start at login. It needs Screen Recording and Accessibility once; always sign it with the same identity, or macOS asks again. Its log: `~/Library/Logs/Bloodsekai.log`. Only one server can have the port: turn the app off in its menu before starting `serve` by hand.

The PC sees the screens the Mac has; nothing on the Mac moves. Only "Add an extra screen" (or `own`) plugs in a 4K 240 Hz one that exists in software and goes when the PC goes.

For trying things here: `blood build bloodsekai.look.main -o build/rehearse`, `blood build bloodsekai.probe.main -o build/probe`, and `build/pattern` from `tools/pattern.m` (clang with Cocoa, Metal, QuartzCore).

## On the PC
Blood 0.0.23 and Clang 23.1.7 are unpacked, not installed, in the folder that `BLOODSEKAI_TOOLS` names (`env.cmd`); on the Mac `BLOODSEKAI_BLOOD` does the same (`env.sh`). Headers and libraries come from the Visual Studio 2019 Build Tools. `tools/uitest.*` expects the PC's copy in `K:\bloodsekai` and an ssh host called `pc`.

    build.cmd                  # bloodsekai.exe with its icon
    env.cmd & blood test

Start: "Bloodsekai" on the desktop or in the Start menu. It keeps in `%USERPROFILE%\.config\bloodsekai`: `key` (bring it over only by ssh), `mac` (the Mac's name), `settings.ini` (window, last screen, keyboard, fps). A second start brings the first window to the front.

From the Mac over ssh there is no desktop to open a window on: start it through a one-time task with `schtasks /it`, and set `BLOODSEKAI_LOG=1` (fps on stderr, the window opens behind the others and takes no keys). `tools/uitest.sh steps.ps1` does all that from the Mac: it presses things in the window and brings pictures of it back. On the Mac `serve told` leaves the screens alone and touches nothing.

**Still to try:** AltGr characters, right Shift, Windows key, Alt+Tab, wheel, double click, dragging, another window in front while a key is held, pulling the network.

Keys: Ctrl is Command, the Windows key is Control, **Win+Space is Spotlight, Alt+Tab changes the Mac's program** (`Hands.lend`); or "Win works as Cmd" in the overview. With Ctrl+Alt+Shift: **1 to 9** or the arrows another screen, **S** the overview, **F** window or whole screen, **Z** mouse and keys stay on the PC until one clicks into the picture, **Q** the end. In whole screen the bar comes when the pointer rests on the red mark at the top in the middle.

## Measured on the M6 (everything on the screen moves, which is the hardest case)
| | fps |
|---|---|
| 4K, on the PC, over the real Wi-Fi (about 207 Mbit/s) | 198 |
| 4K, through the sealed road on this Mac | 180 to 207 |
| 1440p | 230 |
| An earlier way of using the encoder, 4K (the encoder alone) | 63 |

- The difference: Apple's "low latency rate control" is off. Two pictures in the chip at once is best (three: slower and later).
- 27 December: `SpatialAdaptiveQPLevel` 0 makes the chip about 6 % faster at the same sharpness (encoder alone, 4K: 228 to 236 fps for 184 to 213). Whole path, measured while a PC was connected and took its part of the chip, best second: 162 and 200 for 158 and 136. Not yet measured on the PC.
- **Smoother** (`serve smooth`, or the menu of Bloodsekai.app; off by default): the screens stay 4K, the pictures of them are 3200x1800, a little softer. Whole path at the worst moment, the graphics chip busy with something else and a PC connected: old 108 and 147 fps, now 165 and 172, smoother 184 and 186.
- Measured stage by stage: capture 238 fps, copying next to nothing, every wait is for the video chip. In 4K there is nothing left to gain but fewer pixels.
- `build/probe` only says something when a picture comes: keep the pattern moving longer than the probe runs, or the Mac hangs up after five seconds.
- Tried and no faster: the picture in 2 halves or 4 strips, H.264 (a third of the speed or so), three or four pictures at once, compressed input, every `ThroughputMode` and `MotionEstimationSearchMode`, `RealTime` off, temporal layers, slices, coarser pictures (`MinAllowedFrameQP`), `Priority`. No AV1 encoder on the M6. 3200x1800 has room to spare (240 fps even with the chip shared).
- The hardest pictures need about 200 Mbit/s, whatever `mbit` says: the chip does not go lower. Its hard limit (`DataRateLimits`) costs a third of the speed.
- On a slow network there are fewer pictures, not late ones (`full` in `native/mac.m`). A cable at the Mac would make it steadier.

## How it is built
| Where | What |
|---|---|
| `src/wire.blood` | the messages |
| `src/link.blood` | the road: only who has the key file gets on it. X25519 and the shared key, HMAC proofs, AES-256-GCM, a fresh key for every visit |
| `src/hands.blood`, `keys.blood` | clicks, held keys, wheel, PC keys to Mac keys; lets go of everything when the PC is gone |
| `src/serve.blood`, `mac.blood`, `native/mac.m` | the Mac: screen, capture, HEVC, mouse and keys |
| `app/` | Bloodsekai.app for the menu bar |
| `src/look.blood`, `win.blood`, `native/win.c` | the PC: window, decoder, mouse and keys |
| `native/ui.cpp`, `ui.h` | what it draws itself: bar, overview, words (Direct2D; `plan` says where everything is, for drawing and for clicking) |
| `src/probe.blood`, `native/pane.c`, `tools/` | for trying: a counting receiver, a pretend window, something that moves |

ScreenCaptureKit must never be started from the main thread while that waits (`far_choose`): it would never answer.

Known: a pointer moved with the Mac's own mouse is not seen on the PC. No sound. One PC at a time.
