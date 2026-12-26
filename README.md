# Farscreen
See the Mac on the Windows PC and use it with the PC's mouse and keyboard, in 4K at up to 240 pictures a second. Written in Blood (pinned to 0.0.23); one thin native file for each system.

**State, 26 December 2026:** the Mac's side works and is measured. The PC's program works on the Mac with a pretend window (`tools/rehearse.sh`). `native/win.c` (window, decoder, drawing, keyboard hook) has **never been compiled or run**: the PC was off, and this Mac has no Windows headers.

## On the Mac
    . ./env.sh; blood check && blood test
    blood build farscreen.serve.main -o build/farscreen
    build/farscreen pair      # once: makes ~/.config/farscreen/key
    build/farscreen allow     # once: Screen Recording and Accessibility, for the program that starts it
    build/farscreen serve     # words: 4k 1440p 1080p hz=240 mbit=150 port=47910 here mac-keys local told

While the PC is connected the Mac gets a 4K 240 Hz screen that exists only in software, and its desktop moves there with all windows (the old main screen mirrors it). When the PC goes, everything is as before.

For trying things here: `blood build farscreen.look.main -o build/rehearse`, `blood build farscreen.probe.main -o build/probe`, and `build/pattern` from `tools/pattern.m` (clang with Cocoa, Metal, QuartzCore).

## On the PC (to do when it is on)
1. Copy this folder over, and the key: `scp ~/.config/farscreen/key pc:.config/farscreen/key` (make the folder first).
2. Blood 0.0.23 for Windows by hand (its own download does not work there yet), Clang 16 or newer, Windows SDK. GuluGuluBeam decodes HEVC there already, so the decoder should be in place.
3. `blood build farscreen.look.main -o farscreen.exe`, then `farscreen.exe my-mac.local window`. Without `window` it takes the whole screen.
4. Try: fps in the title, AltGr characters, right Shift, Windows key, Alt+Tab, wheel, double click, dragging, another window in front while a key is held, pulling the network.

Ctrl+Alt+Shift with **F**: window or whole screen. **Z**: mouse and keys stay on the PC until one clicks into the picture. **Q**: the end. Ctrl of the PC is Command on the Mac, the Windows key is Control (`mac-keys` leaves them).

## Measured on the M6 (everything on the screen moves, which is the hardest case)
| | fps |
|---|---|
| 4K, through the sealed road on this Mac | 180 to 207 |
| 1440p | 230 |
| GuluGuluBeam's way of using the encoder, 4K (the encoder alone) | 63 |

- The difference: Apple's "low latency rate control" is off. Two pictures in the chip at once is best (three: slower and later).
- The hardest pictures need about 200 Mbit/s, whatever `mbit` says: the chip does not go lower. Its hard limit (`DataRateLimits`) costs a third of the speed.
- On a slow network there are fewer pictures, not late ones (`full` in `native/mac.m`). Over the real Wi-Fi it has not been tried; a cable at the Mac would help.

## How it is built
| Where | What |
|---|---|
| `src/wire.blood` | the messages |
| `src/link.blood` | the road: only who has the key file gets on it. X25519 and the shared key, HMAC proofs, AES-256-GCM, a fresh key for every visit |
| `src/hands.blood`, `keys.blood` | clicks, held keys, wheel, PC keys to Mac keys; lets go of everything when the PC is gone |
| `src/serve.blood`, `mac.blood`, `native/mac.m` | the Mac: screen, capture, HEVC, mouse and keys |
| `src/look.blood`, `win.blood`, `native/win.c` | the PC |
| `src/probe.blood`, `native/pane.c`, `tools/` | for trying: a counting receiver, a pretend window, something that moves |

Known: a pointer moved with the Mac's own mouse is not seen on the PC. No sound. One PC at a time.
