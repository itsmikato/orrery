# orrery

A custom firmware for the M-VAVE FM-1. It turns it into an FM synth where every sound is its own small solar system, and
you can watch it move as you play.

- **One button, one page.** Each page has four values, one for each knob, in the knob's colour.
- **128 sounds to start with**, and room for 128 more from your computer. DX7 sounds work too.
- **A looper with four tracks.** Each track has its own sound, and your loops save themselves.
- **Six effects, an arpeggiator and an LFO.**
- **Keys that feel how hard you play**, and MIDI over USB.

[![Install on The Firmware Hub](https://img.shields.io/badge/install-The%20Firmware%20Hub-4c9bff?style=for-the-badge)](https://thefirmwarehub.com/firmware/orrery/)
[![Play it in the browser](https://img.shields.io/badge/play-in%20the%20browser-46dc82?style=for-the-badge)](https://itsmikato.github.io/orrery/index.html)

<p>
<img src="docs/img/sound-1.png" width="200" alt="Piano 1: six operators on two orbits"> <img src="docs/img/sound-45.png" width="200" alt="Guitar 4: a tilted system with wavy planets"> <img src="docs/img/sound-100.png" width="200" alt="Waves: spiky planets on one orbit"> <img src="docs/img/sound-51.png" width="200" alt="Bass 5: six orbits close together">
</p>

You don't need an FM-1 to try it: [play it in the browser](https://itsmikato.github.io/orrery/index.html).
Everything on one page: the [cheat sheet](https://itsmikato.github.io/orrery/cheatsheet.html).
News and questions: [orrery updates](https://github.com/itsmikato/orrery/discussions/2).

## Install

1. **Back up first.** What you saved with your current firmware may be gone afterwards. Use that firmware's own backup.
2. Connect the FM-1 to a computer with a USB cable that carries data.
3. Open [orrery on The Firmware Hub](https://thefirmwarehub.com/firmware/orrery/) in Chrome or Edge, connect the FM-1 and
   press **Install**. Leave the cable in until the FM-1 has started again.

You can also download `orrery.fwsc` from the [releases](https://github.com/itsmikato/orrery/releases) and install it with
another FM-1 installer.

> **Tested on one FM-1 so far**, with the older flash chip (`0x856014`). It should also run on newer ones (`0xB36014`), but
> nobody has confirmed it yet. If you have one, [tell me how it went](https://github.com/itsmikato/orrery/discussions/2).
> You install it at your own risk.

## The pages

Press a button to open its page. The four knobs change the four values at the top of the screen.

| Button | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | |
|---|---|---|---|---|---|
| **HOME** | tone | feed | attack | release | the whole sound |
| **EDIT** | ratio | fine | level | detune | one operator |
| **ENV** | attack | decay | sustain | release | one operator's envelope |
| **LFO** | rate | shape | pitch | level | slow movement |
| **FX** | | | | | three values for each effect |
| **ARP** | mode | octaves | rate | gate | the arpeggiator |
| **SEQ** | step | rate | gate | length | the looper |
| **GLO** | tempo | swing | glide | transpose | everything |

<p>
<img src="docs/img/page-env.png" width="200" alt="ENV: an operator's envelope"> <img src="docs/img/page-lfo.png" width="200" alt="LFO: three waves"> <img src="docs/img/page-fx.png" width="200" alt="FX: the filter's curve"> <img src="docs/img/page-seq.png" width="200" alt="SEQ: four tracks as four rings">
</p>

The effects are distortion, filter, phaser, chorus, delay and reverb.

## The other controls

| Control | What it does |
|---|---|
| PRESETS | Picks the sound |
| ALGORITHM | Changes how the six operators are connected (32 ways) |
| SELECT | Picks the operator, the effect or the track |
| SEL | Switches what you picked on or off |
| MASTER | Volume |
| OCT− / OCT+ | Octave down or up, both together: back to the middle |
| hold SAVE | Saves the sound and replaces the one you started from |
| hold FX | All effects off |

## How to read the picture

An FM sound is made of six operators. Here they are planets.

- **White** planets are the ones you hear. **Blue** ones shape their sound.
- **Close to the middle** is low, **far out** is high.
- **Big** is loud, **small** is quiet.
- The **green moon** is feedback: the planet that shapes itself.
- The **ring in the middle** is the sound itself. It moves when you play.

## Record a loop

1. Press **SEQ**, then **REC**.
2. Play. Your first note starts the loop.
3. Press **REC** again when you have what you want. **PLAY** stops and starts the loop.
4. Turn **SELECT** to the next track, pick another sound with **PRESETS** and record over it.

Good to know:

- A loop is one to four bars long, and all four tracks share its length.
- **Loops save themselves** about two seconds after the last change. They are still there after you switch it off.
- Hold **REC** to empty the track. **SEL + REC** takes back the last thing you did.
- Want to go step by step? With the loop stopped, press **REC** twice. Each key or chord is then one step, and **SEL** is a pause.

## Your own sounds

- Turn the knobs until you like it, then **hold SAVE**. This replaces the sound you started from.
- Want a factory sound back? The tool below can do that: `--clear 7` brings back number 7.
- **DX7 sounds and backups** go through a small tool on your computer. It's in this repository, and new sounds go into the
  free places from 129 to 256:

```
pip3 install mido python-rtmidi
python3 tools/orrery_load.py BANK.syx                 load DX7 sounds into the next free places
python3 tools/orrery_load.py --backup my-fm1.json     back up your sounds, loop and settings
python3 tools/orrery_load.py --restore my-fm1.json    put them back
```

[Everything it can do](docs/technical.md#sounds-from-a-computer).

## MIDI

Over USB, in and out:

- Notes, with how hard they are played.
- Program change picks a sound. Bank 1 reaches places 129 to 256.
- Turning PRESETS sends the sound's number to your computer, so a recording finds the right sound again.

## Leave orrery again

Make a backup first: going back to the official firmware erases what orrery saved. Then install another firmware, or the
official one, from [The Firmware Hub](https://thefirmwarehub.com).

## If something goes wrong

- **It doesn't start:** after two failed starts the FM-1 goes into its own update mode. The Hub's
  [rescue page](https://thefirmwarehub.com/tools/rescue/) takes it from there.
- **You want to get there yourself:** hold **OCT−** and **OCT+** for five seconds.
- **Start fresh:** hold **SAVE** while you switch it on. This brings the factory sounds back and **deletes your sounds and
  loops**.

## For developers

How it works, how to build it and how to check that a release comes from this source: [docs/technical.md](docs/technical.md).

## Licence

GPL-3.0-only (`LICENSE`); `fm1/hal_fm1.c` and `fm1/app.ld` (not `fm1/lcd_seq.h`, the screen's setup after Felucca) are MPL-2.0 (they follow felucca-bsp's example), and so
is `src/touch.c` (how hard a key is struck: after Charles Vestal's fm1-base, from Velo, MONK-1 and CTL-1).
Third-party parts keep their own licences: see `third_party/licenses/`,
`assets/OFL-SpaceMono.txt` (Space Mono).

Orrery is unofficial and not affiliated with M-VAVE or Teenage Engineering. M-VAVE and FM-1 are trademarks of their owners.
