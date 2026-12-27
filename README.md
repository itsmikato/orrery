# orrery

A custom firmware for the M-VAVE FM-1. It turns it into an FM synth where every sound is its own small solar system, and
you can watch it move as you play.

- **One button, one page.** Each page has four values, one for each knob, in the knob's colour.
- **Twenty-one instruments with five versions each**, picked for making songs: electric pianos, basses, pads, tape and lo-fi
  sounds, five drum kits. And room for 128 more sounds from your computer. DX7 sounds work too.
- **A looper with four tracks.** Each track has its own sound, and your loops save themselves.
- **Six effects, an arpeggiator and an LFO.**
- **Keys that feel how hard you play** and when you lean on them, and MIDI over USB.
- **Record it over the USB cable**, straight into a computer.

[![Install on The Firmware Hub](https://img.shields.io/badge/install-The%20Firmware%20Hub-4c9bff?style=for-the-badge)](https://thefirmwarehub.com/firmware/orrery/)
[![Play it in the browser](https://img.shields.io/badge/play-in%20the%20browser-46dc82?style=for-the-badge)](https://mikato.studio/orrery)

<p>
<img src="docs/img/sound-1.png" width="200" alt="Dusk Wurl: amber planets with rings around them"> <img src="docs/img/sound-37.png" width="200" alt="Haze: pink, with a glow around the middle"> <img src="docs/img/sound-58.png" width="200" alt="Syn Pluck: green planets with rings"> <img src="docs/img/sound-76.png" width="200" alt="Syn Brass: golden rays from the middle">
</p>

You don't need an FM-1 to try it: [play it in the browser](https://mikato.studio/orrery).
Everything on one page: the [cheat sheet](https://mikato.studio/orrery/cheatsheet.html).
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
| **FX** | *its three values* | | | for: a track or ALL | the effect SELECT picked |
| **ARP** | mode | octaves | rate | gate | the arpeggiator |
| **SEQ** | step | rate | gate | length | the looper |
| **GLO** | tempo | swing | glide | transpose | everything; SELECT: how the keys feel |

<p>
<img src="docs/img/page-env.png" width="200" alt="ENV: an operator's envelope"> <img src="docs/img/page-lfo.png" width="200" alt="LFO: three waves"> <img src="docs/img/page-fx.png" width="200" alt="FX: the filter over the planets"> <img src="docs/img/page-seq.png" width="200" alt="SEQ: the four tracks round each other">
</p>

The effects are distortion, filter, phaser, chorus, delay and reverb. SELECT picks one, SEL switches it.
KNOB 4 says whom it is for: a track, or ALL for everything you hear.
ALL has a seventh, past reverb: **PUMP**. Each kick of a drum kit pushes the other sounds down for a moment: DEPTH is how far, TIME how
long they take to come back.
Tap SEL and the effect stays on. Hold SEL and it is on only while you hold it; delay and reverb ring out after that.
Turn a knob fast for larger steps. ALL's effects are not kept when the FM-1 is switched off.

## The other controls

| Control | What it does |
|---|---|
| PRESETS | Picks the instrument, then your own sounds |
| ALGORITHM | Picks one of the instrument's five versions (on HOME, SEQ and ARP). On the other pages it changes how the six operators are connected (32 ways) |
| SELECT | Picks the operator, the effect or the track. On GLO it sets TOUCH: LIGHT if you play softly, MEDIUM, HEAVY if everything comes out too loud, or FIXED for the same loudness on every note |
| SEL | Switches what you picked on or off |
| hold SEL on HOME | Plays the sound as it was before you changed it. Let go: with your changes |
| SEL + HOME, on HOME | Undoes your changes to the sound; again: brings them back |
| MASTER | Volume |
| OCT− / OCT+ | Octave down or up, both together: back to the middle |
| hold SAVE | Saves an edit. Built-in instruments stay untouched; the first save makes a copy in your sounds |
| hold FX | All effects off (on ALL: only those of ALL) |

## Play an arpeggio over the loop

Press **ARP** while the loop plays: the arpeggio runs in time with it, in the sound you have picked. The notes sit on a spiral, one turn per octave, higher notes further out. The green dot shows where the loop is.

1. **SEL** is HOLD: tap keys and the notes stay. **SEL** again is LOOP: the arpeggio goes on and the keys are free for a melody.
2. **REC** writes the arpeggio into the picked track. An empty track takes the arpeggiator's RATE.
3. **REC** again: the track plays it now, and the arpeggiator lets go.

**PLAY** on the ARP page stops the arpeggio, on the other pages the loop.

## Play a drum kit

Turn **PRESETS** past Percussion to **21**, the drum kits. Turn **ALGORITHM** to change all twelve hits together.
The five versions are **TAPE KIT** (dry and dead, onto a tape), **BOX KIT** (a small rhythm box), **DUST KIT** (a worn sample),
**FELT KIT** (soft kick, brushes) and **AMP KIT** (a long low kick through an amp).

HOME follows the last drum struck on the selected track. Play a kick and a hat in turn to see how
their operator shapes, sizes and orbits differ. The same twelve hits repeat each octave.
Try **C** and **F♯** together for a kick and closed hat, then **D** for a snare.

| Keys | Hits in order |
|---|---|
| C, C♯, D, D♯ | Kick, rim, snare, low cowbell |
| E, F, F♯, G | Floor tom, low tom, closed hat, mid tom |
| G♯, A, A♯, B | Pedal hat, high tom, open hat, high cowbell |

A closed or pedal hat cuts off the open hat on that track. **TONE** and effects shape the whole kit.
Operator and envelope edits change the kick. Hold **SAVE** outside SEQ to make your own copy.

Press **SEQ**, then **REC** and play the kick. Add hats and snare as the loop comes around.
Each step holds up to four notes and uses the hardest strike for all of them. In step recording,
a new chord replaces the step. Pick another track with **SELECT** to play a melody over the drums.

## How the keys feel

- **Play harder** and a sound gets louder and brighter. Too soft or too loud for you? **GLO**, then turn **SELECT**: TOUCH is LIGHT,
  MEDIUM, HEAVY or FIXED (every note the same). The lower 20 keys also even out a little as you play. Both are remembered.
- **Lean on a held key** and the note wavers and gets brighter and a little louder. This works on the lower 20 keys, not on the drum kits.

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
3. Press **REC** again when you have what you want. **PLAY** starts the loop, and stops it when the bar is over (press it twice to stop at once).
4. Turn **SELECT** to the next track, pick another sound with **PRESETS** and record over it.

The track you picked is the large line outside: it goes out for high notes and in for low ones. The other three are the small
rings inside. The green hand shows where the loop is; it is red while you record.

Good to know:

- A loop is one to four bars long, and all four tracks share its length. The marks at the edge are the bars.
- **Loops save themselves** about two seconds after the last change. They are still there after you switch it off.
- Hold **REC** to empty the track. **SEL + REC** takes back the last thing you did.
- **Mute tracks for a break:** while the loop plays, hold **SEL** and press **F, G, A or B** (the lowest four white keys) for track 1, 2, 3 or 4.
  It goes silent on the next bar. The same again brings it back. This works on HOME too.
- **Play first, no beat:** turn **KNOB 4** (length) left to **FREE** while the loop is empty. Then press **REC**, play, and press **REC** again
  on the "one". The looper works out the tempo and the bars from your playing, also when you press REC a little early or late. It stays on FREE for the next empty loop.
- Want to go step by step? With the loop stopped, press **REC** twice. Each key or chord is then one step, and **SEL** is a pause.

## Your own sounds

**Coming from 1.3 or older?** The built-in sounds are new. Your own sounds (129 to 256) and your loops stay as they are, and a
built-in sound you had changed moves to your next free place. Make a backup first anyway.

- Turn the knobs until you like it, then **hold SAVE**. Built-in instruments stay as they came; the first save makes a copy in your sounds. Later saves replace that copy.
  The copy has a number after its name (SOFT PLU 2: names have ten letters).
- Turn a knob fast and it takes larger steps. Slowly, it is exact.
- Changes you did not save stay while you try other sounds, until you switch the FM-1 off (the last 16 changed sounds).
- Want an instrument back as it was? The tool below can do that. The five versions of instrument 1 are places 1 to 5, those of
  instrument 2 are 6 to 10, and so on: `--clear 7` brings back the second version of instrument 2.
- **DX7 sounds and backups** go through a small tool on your computer. It's in this repository, and new sounds go into the
  free places from 129 to 256:

```
pip3 install mido python-rtmidi
python3 tools/orrery_load.py BANK.syx                 load DX7 sounds into the next free places
python3 tools/orrery_load.py --backup my-fm1.json     back up your sounds, loop and settings
python3 tools/orrery_load.py --restore my-fm1.json    put them back
```

[Everything it can do](docs/technical.md#sounds-from-a-computer).

## Record over USB

Connect the FM-1 to a computer with the USB cable and pick **orrery** as the audio input in your music program. You
record what the speaker plays, in stereo at 44.1 kHz. MASTER changes how loud it is; at zero, the
recording is silent too. The first time, your Mac may ask if the accessory may connect: press **Allow**.

On a Mac, if only short blips get recorded: click the orange microphone in the menu bar while your music program is open and
set **Mic Mode** to **Standard**. Voice Isolation takes music for noise and removes it.

While you record, a changed loop waits with saving itself, so your recording has no gap in it. It's saved when the recording
stops, or after half a minute without playing. SAVE breathes until then.

## MIDI

Over USB, in and out:

- Notes, with how hard they are played and how much you lean on them (aftertouch).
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
