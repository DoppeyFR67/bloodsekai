<div align="center">

<h1><img src="art/name.png" alt="Bloodsekai" width="82%"></h1>

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="art/banner.png">
  <img src="art/banner.webp" alt="Reincarnated in the Blood programming language as a Windows to Mac remote control app. Light novel cover: a small living monitor with a red screen and a crimson cape raises a giant mouse cursor as a sword." width="100%">
</picture>

<br>

[![Written in Blood](https://img.shields.io/badge/written_in-BLOOD_🩸-B3182B?style=for-the-badge&labelColor=0F1014)](https://github.com/anomalyco/blood)
![198 fps in 4K](https://img.shields.io/badge/4K-198_FPS-FF5263?style=for-the-badge&labelColor=0F1014)
![Up to 240 Hz](https://img.shields.io/badge/up_to-240_HZ-FF5263?style=for-the-badge&labelColor=0F1014)
![AES-256-GCM](https://img.shields.io/badge/sealed_with-AES--256--GCM-5B8DEF?style=for-the-badge&labelColor=0F1014)
![11 of 11 tests pass](https://img.shields.io/badge/tests-11_%2F_11-5B8DEF?style=for-the-badge&labelColor=0F1014)
[![MIT license](https://img.shields.io/badge/license-MIT-FFC83D?style=for-the-badge&labelColor=0F1014)](LICENSE)

### Your Mac's screens. Your Windows PC. 4K at nearly 200 fps. Over Wi-Fi.

**[⚔️ Begin the quest](#️-the-summoning-ritual)** &nbsp;·&nbsp; **[✨ Skills](#-unique-skills)** &nbsp;·&nbsp; **[⌨️ Spellbook](#️-the-spellbook)** &nbsp;·&nbsp; **[🧪 Forbidden knowledge](#-forbidden-knowledge-the-technical-part)**

<a href="https://github.com/DoppeyFR67/bloodsekai"><img src="https://img.shields.io/badge/⭐_Star_this_repo-grant_it_EXP-FFC83D?style=for-the-badge&labelColor=0F1014" alt="Star this repo, grant it EXP"></a>

</div>

<img src="art/drip.svg" alt="" width="100%">

## 📖 Synopsis

<img src="art/mascot.png" alt="The hero: a small monitor with a red screen, a crimson cape and a mouse cursor for a sword" width="260" align="right">

I was an ordinary screen sharing idea. Blurry. Laggy. Sixty frames on a good day.

Then a truck hit me.

When I opened my eyes I was in another world, one where everything is written in **Blood**. A goddess looked at my stats, sighed, and handed me a single cheat skill:

> *"You may show any Mac on any Windows PC. In 4K. At 198 frames per second. Now please leave, there is a queue."*

So now I live in a title bar. My name is **Bloodsekai**. I put your Mac's screens on your PC, and your PC's mouse and keyboard on your Mac, so fast you forget there are two computers.

**This is my story.**

<br clear="right">

<img src="art/status.svg" alt="Status window. Name: Bloodsekai. Class: Screen Summoner. 198 fps in 4K over Wi-Fi, 230 fps in 1440p, up to 240 Hz, AES-256-GCM, 11 of 11 tests passed. Curse: no sound yet." width="100%">

## ✨ Unique skills

| | Skill | What it does |
|:---:|---|---|
| ⚡ | **Godspeed** | 4K at **198 fps** over real Wi-Fi, with *everything* on the screen moving. That was the hard mode test. |
| 🪟 | **All-Seeing Eye** | Every screen of your Mac is a tab. The overview shows all of them as small live pictures. |
| 👻 | **Summon: Phantom Display** | One click conjures an extra 4K 240 Hz screen that exists only in software. It vanishes when you leave. |
| 🧠 | **Muscle Memory** | Ctrl acts as Cmd. Win+Space opens Spotlight. Alt+Tab switches Mac apps. Your fingers never find out. |
| 🛡️ | **Blood Pact** | Both machines share one secret key. Strangers do not get an error message. They get silence. |
| 🫳 | **Graceful Death** | Connection gone? Every held key and mouse button on the Mac is let go. No haunted Shift key. |
| 🎚️ | **Smoother Mode** | Trade a little sharpness for even more frames, from the Mac's menu bar. |
| 🪶 | **Featherweight** | The Windows app is one `.exe` of **under 1 MB**. No Electron was reincarnated in the making of this app. |

<img src="art/drip.svg" alt="" width="100%">

## ⚔️ The summoning ritual

**Your party:** a Mac with Apple Silicon (macOS 15 or newer), a PC with Windows 10 or 11, and one network for both.
There are no downloads. You forge it yourself, or you do what everyone does:

### 🤖 The lazy route: let your clanker build it

Paste this into your coding agent, once on the Mac and once on the PC:

```text
Set up Bloodsekai from https://github.com/DoppeyFR67/bloodsekai on this computer.
Read README.md and docs/NOTES.md first. Use Blood 0.0.23 exactly, not a newer one.
On a Mac: run the tests, then app/build.sh, then build/bloodsekai pair. Tell me when to
allow Screen Recording and Accessibility; I click those myself.
On Windows: run the tests, then build.cmd. Ask me for my Mac's name, and bring the key
file over from the Mac with scp. Never print the key or paste it into the chat.
Ask me before you install anything.
```

Made of flesh, or just curious? Here is the long way:

```sh
git clone https://github.com/DoppeyFR67/bloodsekai.git
```

### Chapter 1: Awaken the Mac 🍎

```sh
# Blood, exactly this version: the language is young and changes fast
curl -fsSL https://blood-lang.org/install.sh | sh -s -- --version 0.0.23
export PATH="$HOME/.blood/bin:$PATH"

cd bloodsekai
mkdir -p build
app/build.sh                 # forges Bloodsekai.app into ~/Applications
build/bloodsekai pair         # makes the secret key, once
open ~/Applications/Bloodsekai.app
```

Say yes to **Screen Recording** and **Accessibility**. Bloodsekai now lives in your menu bar and starts with your Mac.

### Chapter 2: Forge the blade on Windows 🪟

You need [Blood 0.0.23 for Windows](https://github.com/anomalyco/blood/releases/tag/v0.0.23), Clang 16 or newer and the Visual Studio 2019 Build Tools. Another edition? Change the one path in `env.cmd`.

```bat
cd bloodsekai
.\build.cmd
```

Out comes `bloodsekai.exe`, icon and all. If it says it cannot decode the picture, get the *HEVC Video Extensions* from the Microsoft Store.

### Chapter 3: The blood pact 🩸

Carry the key from the Mac to the PC, over ssh and nothing else, and tell Bloodsekai which Mac is yours:

```powershell
mkdir $HOME\.config\bloodsekai -Force
scp you@your-mac.local:.config/bloodsekai/key $HOME\.config\bloodsekai\key
"your-mac.local" | Set-Content $HOME\.config\bloodsekai\mac
.\bloodsekai.exe
```

**The gate opens.** Pick a screen and go. 🎉

## ⌨️ The spellbook

| Cast | Effect |
|---|---|
| <kbd>Ctrl</kbd> + anything | <kbd>⌘ Cmd</kbd> + anything |
| <kbd>Win</kbd> + <kbd>Space</kbd> | Spotlight |
| <kbd>Alt</kbd> + <kbd>Tab</kbd> | Switch between Mac apps |
| <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>1</kbd>…<kbd>9</kbd> or arrows | Jump to another Mac screen |
| <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>S</kbd> | Overview of all screens |
| <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>F</kbd> | Window or full screen |
| <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>Z</kbd> | Mouse and keys stay on the PC until you click the picture |
| <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>Shift</kbd> + <kbd>Q</kbd> | Quit |

Prefer the Windows key as Cmd? There is a switch for that in the overview.

## 💀 Known weaknesses

Every hero has some. Better you hear them from me:

- **Silence.** No sound yet.
- **Solo player.** One PC at a time.
- **Invisible hand.** If someone moves the Mac's *own* mouse, you don't see that pointer on the PC.
- **Untested spells.** The keyboard tricks pass their automated tests, but AltGr characters, dragging and a few others still need a proper beating by hand.
- **Young magic.** Blood itself is early pre-alpha, and its authors say so loudly. Keep Bloodsekai in your home network, not on the open internet.

<img src="art/drip.svg" alt="" width="100%">

## 🧪 Forbidden knowledge (the technical part)

*You have entered the restricted section of the library. The jokes get quieter here.*

### How it flows

```mermaid
flowchart LR
    subgraph MAC["🍎 Mac"]
        A["ScreenCaptureKit"] --> B["HEVC encoder<br/>VideoToolbox"]
        K["Mouse and keys<br/>CGEvent"]
    end
    subgraph ROAD["🩸 Sealed road, TCP 47910"]
        R["AES-256-GCM<br/>one key per direction"]
    end
    subgraph PC["🪟 Windows PC"]
        C["HEVC decoder<br/>Media Foundation"] --> D["Direct3D 11<br/>and Direct2D"]
        I["Mouse and keyboard"]
    end
    B --> R --> C
    I --> R --> K
```

The logic is Blood. Each system gets one thin native layer: Objective-C on the Mac, C and C++ on Windows.

<details>
<summary><b>🛡️ The blood pact, in detail</b></summary>
<br>

Whoever is on this connection can type on your Mac, so nobody gets on it without the key file.

```mermaid
sequenceDiagram
    participant PC as 🪟 PC
    participant Mac as 🍎 Mac
    PC->>Mac: new public key, 16 random bytes, proof 1
    Note over Mac: Wrong proof? Say nothing, hang up.
    Mac->>PC: new public key, 16 random bytes, proof 2
    PC->>Mac: proof 3
    Note over PC,Mac: Fresh keys for this visit, one per direction
```

- **Proofs** are HMAC-SHA256 with the shared 32-byte key over everything said so far.
- **Session keys** come from X25519 *and* the shared key through HKDF, so a key file stolen later does not open what was recorded earlier.
- **Records** are AES-256-GCM with the record number as the nonce.
- The third proof stops someone from replaying an old greeting.

Homemade protocol, standard building blocks, no outside audit. See [`src/link.blood`](src/link.blood).

</details>

<details>
<summary><b>⚡ The speed, measured</b></summary>
<br>

On an M6 Mac with everything on the screen moving, which is the hardest case:

| | fps |
|---|---:|
| 4K, on the PC, over real Wi-Fi (about 207 Mbit/s) | **198** |
| 4K, whole path on the Mac alone | 180 to 207 |
| 1440p | **230** |
| 4K, our earlier way of using the encoder (the encoder alone) | 63 |

What made the difference:

- Apple's "low latency rate control" is **off**. Yes, off.
- Exactly two pictures in the video chip at once. Three is slower *and* later.
- On a slow network you get fewer pictures, not late ones.

What we tried that was no faster: splitting the picture into halves or strips, H.264, three or four pictures at once, compressed input, temporal layers, slices, and every throughput and motion search mode there is. The full list is in the [developer notes](docs/NOTES.md).

</details>

<details>
<summary><b>🗺️ Map of the realm</b></summary>
<br>

| Where | What |
|---|---|
| [`src/wire.blood`](src/wire.blood) | The messages |
| [`src/link.blood`](src/link.blood) | The sealed road: greeting, keys, encryption |
| [`src/hands.blood`](src/hands.blood), [`keys.blood`](src/keys.blood) | Clicks, held keys, wheel, PC keys to Mac keys |
| [`src/serve.blood`](src/serve.blood), [`mac.blood`](src/mac.blood), [`native/mac.m`](native/mac.m) | The Mac side: screens, capture, HEVC, input |
| [`src/look.blood`](src/look.blood), [`win.blood`](src/win.blood), [`native/win.c`](native/win.c) | The PC side: window, decoder, input |
| [`native/ui.cpp`](native/ui.cpp) | Title bar and overview, drawn with Direct2D |
| [`app/`](app) | Bloodsekai.app for the Mac's menu bar |
| [`tools/`](tools), [`src/probe.blood`](src/probe.blood) | Rehearsals, measuring, icons |

</details>

<details>
<summary><b>🔧 Training grounds (development)</b></summary>
<br>

```sh
. ./env.sh                   # on Windows: env.cmd
blood check && blood test    # 11 tests, no second computer needed
```

The Mac's server can also be started by hand, with words for what you want:

```sh
build/bloodsekai serve 4k hz=240 mbit=150 port=47910
#   4k | 1440p | 1080p    largest picture, and the size of the extra screen
#   smooth                3200x1800 pictures, more of them
#   own                   begin with an extra screen
#   mac-keys              Ctrl stays Ctrl
#   local                 only this Mac may connect
#   told                  say what mouse and keys would do, touch nothing
```

Everything else, including what was learned the hard way, is in the [developer notes](docs/NOTES.md).

</details>

## ❓ Questions from the guild

**Why "Bloodsekai"?**
Blood, the language, plus isekai, the genre where a truck sends you to another world.

**And the long title?**
That is the full light novel title. Say it in one breath and you gain a level.

**Can I use it, change it, ship it?**
Yes. It is [MIT](LICENSE): do what you like, keep the license text with it.

**Does it work from Mac to Windows too?**
Not in this volume.

<img src="art/drip.svg" alt="" width="100%">

<div align="center">

### If this made your Mac feel one desk closer, leave a ⭐

*The author gains 1 EXP per star. The app gains self-esteem.*

<sub>Built with <a href="https://github.com/anomalyco/blood">Blood</a>. Key table values follow Chromium's <code>dom_code_data.inc</code>.<br>
An independent project, not affiliated with Apple, Microsoft or the makers of Blood. No trucks were harmed.</sub>

**To be continued in Volume 2…**

</div>
