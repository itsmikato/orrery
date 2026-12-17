# orrery

(Called orbit while it was made; renamed for its first release, as another FM-1 firmware has that name.
The messages a computer sends it still begin with `orb`, and a backup from then is still taken.)

A small custom firmware for the M-VAVE FM-1: one six-operator FM sound, a page a button, four values in the
colours of KNOB 1..4 over one picture. Unofficial; not affiliated with M-VAVE or Teenage Engineering.

**New versions, questions, ideas:** [orrery updates](https://github.com/itsmikato/orrery/discussions/2). Subscribe there to hear
about the next one.

Status: version 1.1.0 (1.0 was released 2026-11-30; the packages are on the releases page). Everything runs in the browser
emulator and is covered by `tests/smoke.mjs`. On hardware it runs on one FM-1 (the first flash part, JEDEC
856014): screen, sound, panel, LEDs, saving, and loading sounds from a computer as its owner saw them; installed
from the official V15 and from Felucca, and left again for V15. The code takes the newer flash part (B36014)
too, but has not run on one. Since 1.0.1 the FM-1's second core renders some of the looper's tracks (GLO says
"2 cores" then): it runs on that one unit; on a unit whose second core misreads or does not answer, it is left
alone and everything runs on one core, as before. Going back to the official firmware erases what orrery saved: take a backup first.
See "The device" below before installing it.

All of it on one page: the [cheat sheet](https://itsmikato.github.io/orrery/cheatsheet.html)
(`web/emu/cheatsheet.html`). To play it in a browser: [itsmikato.github.io/orrery](https://itsmikato.github.io/orrery/index.html).

## The instrument

One button, one page; KNOB 1..4 are the four values on it, SELECT picks the operator, effect or track.

| Page | The four values |
| --- | --- |
| HOME | tone, feed, attack, release |
| EDIT | ratio, fine, level, detune of the picked operator |
| ENV | attack, decay, sustain, release of the picked operator |
| LFO | rate, shape, pitch, level |
| FX | three values of the picked effect: distortion, filter, phaser, chorus, delay, reverb |
| ARP | mode, octaves, rate, gate |
| SEQ | step and rate of the picked track, gate, the loop's length; four tracks in one loop, recorded by playing |
| GLO | tempo, swing, glide (above 0: one note at a time), transpose |

ALGORITHM turns through the 32 wirings, PRESETS through the sounds.

The sequencer is one loop, one to four bars long (LENGTH), with four tracks in it; the picture is as many
loops of one line (a circle, an eight, three, four). A track's RATE is how
finely it divides the loop: in one bar a sixteenth track has 16 steps, an eighth track 8, a sixteenth-triplet
track 24, so the tracks always come round together. The track picked is the
instrument in the hands: it sounds as the keys do, so PRESETS and every page change it while it plays. Picking
another track leaves this one with the sound it has then, and it plays on with it; a track come back to brings
its sound back. REC records onto the picked track (held: empties it). Pressed once it says REC: the loop is recorded as it is
played. Stopped, it waits: the first key starts the loop and is its first note, and what is played after lands in
the step nearest to it and lasts as long as its key was held (a note has its length in steps; GATE is the
share of it that sounds, for all of them together; the track's next note ends it at the latest); a quiet tick marks every beat, higher on the bar's first, and a red dot beside REC
shows it; PLAY stops it. Pressed again it says STEP: the loop stands still, a step a key or chord,
and SEL leaves a step empty. Once more: off. SEL, while playing, silences the track and brings it back. SEL held and REC takes back
what was last done to the picked track: what was recorded since REC was switched on, its emptying, a copy onto it
(again: brings it back). SEL held and SELECT copies the picked track's notes onto the next track that way and goes
there, to give the same line another sound.
Stopped, the keys light the notes of the step SELECT is on. Every track has its own distortion, filter and phaser, as its sound has them; chorus, delay and reverb there
is one of each, set as the picked track's sound has them, and every track sends as much of itself into them as
its own MIX says. SAVE held on the SEQ
page stores the tracks with their sounds and the settings (the sound in the hands as it is, edits and
effects too), and no sound to a place; on the other pages SAVE
stores the sound, and the tracks with it. Loops keep themselves, SAVE or not: while any track has a note, the tracks
with their sounds, the sound in the hands and the settings are kept two seconds after the last change (at least every
ten while they go on changing), playing or not, and are there again when the instrument is switched on. An emptied
loop stays empty. A changed sound goes into its place only with SAVE. (`src/keep.c`: a record of its own in the flash
each time, beside what SAVE keeps, after the way h1 does it; a power-off in the middle of one leaves the one before.) The keys feel how hard they are struck: harder is
louder and, as far as a sound's operators listen to it, brighter. (There are no velocity sensors; the strength is
read from the resistance of the carbon pill under each key, `src/touch.c`. The seven top keys are read more
coarsely.) The looper keeps it step by step, the arpeggiator note by note, and it goes out over USB-MIDI as the
notes' velocity; notes coming in are played with theirs.

Over USB-MIDI a program change picks a sound, on any channel: programs 0..127 are the places 1..128. Bank select
(CC 0 or CC 32) at 1 before it reaches the places 129..256, both at 0 go back; the bank is kept until the
next bank select. An empty place leaves the sound as it is.
Turning PRESETS sends the same out on channel 1: bank select (CC 0, CC 32), then the program change, so a
recording made on a computer brings the sound back when it is played.

## Sounds

256 places. 1..128 start as the stock factory bank, 129..256 are empty until a sound is put there; PRESETS
passes over empty places. Any of the 256 can be replaced.

- SAVE held: the sound as it is now is saved into the place it is in, over what was there. Nothing is asked
  and no other place is touched. A factory sound changed this way comes back with `orrery_load.py --clear`.
- A sound is the DX7 voice plus orrery's own: tone, attack, release, and the six effects with their values.
- SAVE held while switching on: everything back to the factory's (your places empty, no patterns).

### From a computer

`tools/orrery_load.py` (Python 3 with `mido` and `python-rtmidi`) talks to the FM-1 over USB. Sounds come from
DX7 files: 32-voice cartridges (`.syx`, 4104 bytes), several in one file, or single voices.

```
orrery_load.py BANK.syx --list            the sounds in a file
orrery_load.py BANK.syx --hear 7          play one on the FM-1 without storing it (SAVE keeps it)
orrery_load.py BANK.syx                   all of them into the next empty places
orrery_load.py BANK.syx --only 1,5,9-12   only these
orrery_load.py BANK.syx --to 161          into 161 and on, replacing what is there
orrery_load.py --set SET.json             sounds with effects and settings (the format: `orrery_load.py --help`)
orrery_load.py --rename 129 "MY PAD"      another name for a place's sound
orrery_load.py --clear 129-160            places as they were at first (1..128: the factory's sound again)
orrery_load.py --status                   how many places are in use
orrery_load.py --backup FILE.json         all 256 sounds, the four tracks with their sounds and the settings into a file
orrery_load.py --restore FILE.json        a backup back onto the FM-1
```

Imported DX7 sounds arrive without effects (a DX7 file has none). The firmware answers every message, so the
command sends a lost one again and says itself whether a load is in; a load counts only when every voice
arrived. The messages are SysEx under the non-commercial id (`F0 7D 'o' 'r' 'b' ..`), described in `src/app.c`
above `app_sysex`. No DX7 sounds are part of this repository beyond the stock bank.

## Layout

| Path | What |
| --- | --- |
| `src/hal.h` | What the firmware asks of the machine: input, clock, screen, audio |
| `src/synth.c` | Voices, notes and the patch on top of the FM core |
| `src/gfx.c` | Drawing into one full frame: lines, circles, text |
| `src/app.c` | The loop: read the panel, play, draw the page |
| `web/hal_web.c` | The browser backend |
| `web/emu` | The page and its audio worklet (from Felucca's emulator page, GPL-3.0) |
| `tools/site.sh` | The page for a web site, with a zip of this version's source beside it (`?embed`: inside another page) |
| `fm1/hal_fm1.c`, `fm1/app.ld` | The device backend on felucca-bsp (MPL-2.0), and the memory layout |
| `src/keep.c` | The loop that keeps itself: records in the flash |
| `src/play.c`, `src/fx.c` | The clock, arpeggiator and sequencer; the six effects |
| `tools/check_fm1.py` | Checks on the device build that need no device |
| `tools/orrery_load.py` | Sounds, sets, names and backups between a computer and the FM-1 |
| `tools/` | Generators: the font, the factory voices |
| `tests/smoke.mjs` | Boots the browser build, plays voices, checks sound and screen |
| `tests/fixtures/` | A store written by the layout before, for the test that carries saved sounds over |
| `tests/shot.mjs` | Renders the pages to PNG files without a browser |
| `third_party/felucca` | The FM core (`fm6_core.c`, Apache-2.0, a C port of msfa) and its table generators |
| `third_party/mvave` | The stock FM-1 V15 factory bank (Apache-2.0, from M-VAVE's fm1_open) |

## Build and run (browser)

Needs Emscripten and a Python 3 with Pillow.

```
PYTHON=../.venv/bin/python ./build_web.sh
node tests/smoke.mjs
python3 -m http.server 8732 --directory build/emu
```

## The device

```
PYTHON=../.venv/bin/python ./build_fm1.sh      # -> build/fm1/orrery.fwsc
```

Needs, besides the above: Docker (the JieLi toolchain is Linux x86-64), the JieLi toolchain and AC79 SDK as
Felucca's `BUILDING.md` describes, and a Felucca checkout built once (its hardware layer `firmware/bsp` and its
update loader `build/loader/ota.bin` are used).

GitHub builds the package from this source too and signs it. To check that a released `orrery.fwsc` (1.1.0 or later)
is what the source gives:

```
gh attestation verify orrery.fwsc --repo itsmikato/orrery --signer-workflow zvenson/fm1-build/.github/workflows/build.yml
```

What is known and what is not:

- Built and checked without a device: the image fits (about 101 KB of 581 KB flash, 296 KB of 432 KB RAM), starts
  with the entry stub, the RAM-run flash code calls nothing, and none of our own code has a 64-bit multiply
  beside 16-bit loads (felucca-bsp `docs/CPU.md`). The FM core has that pattern, as it does in Felucca's own firmware.
- Seen on one unit: it boots, draws, reads the panel, plays, lights its LEDs, saves, and takes and gives sounds
  over USB (a backup has been read from it; a restore has only run in the emulator); the button and encoder
  numbering (Felucca's default table) was right there. Twelve notes with delay, reverb and chorus on take about
  70 % of the processor (GLO shows the load); above 85 % the firmware lets fewer notes sound. Not yet tried: a
  unit with the newer flash part (UC25HQ80).
- The safety net is felucca-bsp's: two boots in a row that do not live two seconds end in the chip's update
  mode (UBOOT); OCT- and OCT+ held five seconds go there too; the update entry answers the installer over USB-MIDI.
  From UBOOT, felucca-bsp's `tools/fm1_rescue.py` writes M-VAVE's stock firmware back from a Mac; its current
  version accepts both flash parts (older copies only the older one).

Before the first install on a unit: install Felucca's release, enter UBOOT from it (OCT- and OCT+ held) and run
the rescue tool without `--write`: it names the flash part and saves a backup, and shows that the way out works
on that unit. Install with felucca-bsp's `tools/fm1_install.py build/fm1/orrery.fwsc`.

## Licence

GPL-3.0-only (`LICENSE`); `fm1/hal_fm1.c` and `fm1/app.ld` (not `fm1/lcd_seq.h`, the screen's setup after Felucca) are MPL-2.0 (they follow felucca-bsp's example), and so
is `src/touch.c` (how hard a key is struck: after Charles Vestal's fm1-base, from Velo, MONK-1 and CTL-1).
Third-party parts keep their own licences: see `third_party/licenses/`,
`assets/OFL-SpaceMono.txt` (Space Mono).
