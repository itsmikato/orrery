# orrery: the technical part

What the [README](../README.md) leaves out: how things work inside, how to build it, what has been tested.

Orrery was called orbit while it was made, and renamed for its first release because another FM-1 firmware has that name.
The messages a computer sends it still begin with `orb`, and a backup from then is still taken.

## The drum kits

Instrument 21 uses places 101–105 (MIDI bank 0, programs 100–104). Clearing one restores its
factory version. On upgrade, the old unmodified standalone FM KIT at 128 is removed when
it matches the factory kit at 101. Other sounds at 128 stay in place. The sound and track settings use bit 6 of the effects mask for kit playback.
Bits 0–5 still select effects. The store size and SysEx lengths are unchanged. Keep the full
Orrery backup to preserve kit routing. A DX7 voice alone carries only the kick. Older firmware
cannot play the kit and can discard the flag when saving.

`tools/instruments.py` holds seven patches per kit (`NEW_KITS`); snares and hats are an operator that feeds back on itself until it is noise.
`src/kit.c` unpacks them once. Each kit has a distinct kick transpose, preserved through edits
and renames. Changing that byte externally can change which set of drums plays. HOME uses
the latest foreground drum for the operator picture and lights only that patch’s operators.
The centre scope still shows the mix. EDIT shows the editable kick.
The editable kick travels with the sound. The baked patch mirrors the flag in bit 6 of the
algorithm byte. The synth masks the algorithm to five bits and selects a patch and pitch
per voice while retaining the original key for note-off. Kit keys bypass glide and transpose.
Live recording adds distinct notes to the nearest step. All four notes share one velocity.

## The bank, and the updates from 1.3 and 1.5.1

The 105 sounds are written by `tools/instruments.py`; since 1.4 they are ordered by what a sound does in a song. The 1.3 bank is
still in the firmware, only to recognise a store that holds it (`store_rebank` in `src/app.c`): at the first start places 1..105
get the new bank, a sound of the old one that had been changed moves to the next empty place from 129 on, and one's own sounds,
the loop with its sounds and the settings stay. `tests/smoke.mjs` does this with a store made by the 1.3.0 build
(`tests/store13.mjs`).

After 1.5.1 thirteen places have another sound: the five kits, and HOUSE PNO, STAB STR, OCTA LEAD, GATE VOX, RAVE STAB, MONO BASS,
CLUB BASS and VIBES for HONKY TONK, PIZZICATO, VIBES, MARIMBA, KALIMBA, MUSIC BOX, BELLS and BROKEN. At the first start each of
the old ones that is as it came makes room (`store_retire`); a changed one stays. A loop's tracks keep the sounds they were made
with, except a kit: only its kick is kept with a track, so it becomes the kit in that place now. A copy of an old kit keeps its
kick and gets the other drums of the kit that took its place (`kit_drum`). `tests/store15.mjs` made the store the test uses.

## What has been tested

Everything runs in the browser
emulator and is covered by `tests/smoke.mjs`. On hardware it runs on one FM-1 (the first flash part, JEDEC
856014): screen, sound, panel, LEDs, saving, and loading sounds from a computer as its owner saw them; installed
from the official V15 and from Felucca, and left again for V15. The code takes the newer flash part (B36014)
too, but has not run on one. Since 1.0.1 the FM-1's second core renders some of the looper's tracks (GLO says
"2 cores" then): it runs on that one unit; on a unit whose second core misreads or does not answer, it is left
alone and everything runs on one core, as before. Going back to the official firmware erases what orrery saved: take a backup first.

## The looper in detail

The sequencer is one loop, one to four bars long (LENGTH), with four tracks in it; in the picture it is
once round the middle, with a mark where each bar begins. A track's RATE is how
finely it divides the loop: in one bar a sixteenth track has 16 steps, an eighth track 8, a sixteenth-triplet
track 24, so the tracks always come round together. The track picked is the
instrument in the hands: it sounds as the keys do, so PRESETS and every page change it while it plays. Picking
another track leaves this one with the sound it has then, and it plays on with it; a track come back to brings
its sound back. REC records onto the picked track (held: empties it). Pressed once it says REC: the loop is recorded as it is
played. Stopped, it waits: the first key starts the loop and is its first note, and what is played after lands in
the step nearest to it and lasts as long as its key was held (a note has its length in steps; GATE is the
share of it that sounds, for all of them together; the track's next note ends it at the latest); a quiet tick marks every beat, higher on the bar's first, and the red dot beside REC
shows it. The picked track is drawn large, its line further out the higher the note; the others are small rings inside. Every track is in its instrument's colour, as on HOME: a note is a small ring, full while it sounds, and the track's line lights up and swings with it; a track without a sound yet is grey, a silent one dashed; PLAY stops it when the bar is over (its light red and green in turn until then, and no more is recorded; pressed again, or on the first half beat of a bar: at once; REC: it goes on). REC pressed again it says STEP: the loop stands still, a step a key or chord,
and SEL leaves a step empty. Once more: off. The arpeggiator runs over the loop, its steps taken from the loop's clock; with REC on, its notes go into the picked track, and REC off lets them go. LENGTH below one bar is FREE, to be had while the loop is empty and stands still (and kept with it): the first
recording then has no beat. The first key begins it, REC or PLAY ends it (half a minute at most; SEL + REC throws it away), and it becomes one to
four bars and a tempo of 30 to 300: the number of bars that puts the tempo nearest to 100 and the notes nearest to the picked track's steps, beats and
half beats before the rest, three bars only when they fit clearly better (`free_bars` in `src/app.c`). REC is pressed early or late, so its moment is moved by up to a quarter of a second to where the notes fit best, and the loop goes on from the "one" the player meant. When the last track is emptied, it waits for a new one. SEL, while playing, silences the track and brings it back, at once, when it is let go. SEL held, on SEQ and HOME, makes the lowest four white keys (F G A B) the four tracks: one silent, or back, from the next bar on. SEL held and REC takes back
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
loop stays empty. A changed sound goes into its place only with SAVE. The first SAVE of a built-in instrument copies it
to the next free user place (129..256), leaving the instrument as it came; later saves replace that copy. (`src/keep.c`: a record of its own in the flash
each time, beside what SAVE keeps, after the way h1 does it; a power-off in the middle of one leaves the one before.) The keys feel how hard they are struck: harder is
louder and, as far as a sound's operators listen to it, brighter. (There are no velocity sensors; the strength is
read from the resistance of the carbon pill under each key, `src/touch.c`. The seven top keys are read more
coarsely.) TOUCH (GLO, SELECT) says how firm a press has to be: LIGHT, MEDIUM, HEAVY; FIXED plays every note at 100.
Each lower key learns from presses firmer than its setting expects, within a limit, and never from soft ones; the setting and what the keys
have learnt keep themselves some seconds after the last note (SAVE stores the setting at once). Turning TOUCH starts the keys anew. The looper keeps it step by step, the arpeggiator note by note, and it goes out over USB-MIDI as the
notes' velocity; notes coming in are played with theirs.

A held key that is leant on does more (pressure, `touch_pressure` in `src/touch.c`, the way MONK-1 and Felucca read it): its
note wavers at the sound's own LFO, 8 cents each way with all of it and up to 32 in a sound whose LFO already moves the
pitch, its modulators open by up to 6 dB, so it gets brighter, and it gets up to 2 dB louder; a softly played note gets
more of both, part of what the soft press had left out. No page and no knob: every sound does it. Only the 20
lower keys (F3 .. C5); not a kit's pads, not keys that feed the arpeggiator. It counts from a quarter of a second after the
key is down, once the key has settled. It goes out over USB-MIDI as each note's
aftertouch; aftertouch and channel pressure coming in do the same to the notes they name.


## MIDI in detail

Over USB-MIDI a program change picks a sound, on any channel: programs 0..127 are the places 1..128 (1..105: the twenty-one instruments, five versions each). Bank select
(CC 0 or CC 32) at 1 before it reaches the places 129..256, both at 0 go back; the bank is kept until the
next bank select. An empty place leaves the sound as it is.
Turning PRESETS sends the same out on channel 1: bank select (CC 0, CC 32), then the program change, so a
recording made on a computer brings the sound back when it is played.

## Sounds from a computer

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
orrery_load.py --clear 129-160            places as they were at first (1..105: the instruments' sounds again, the others empty)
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
| `tools/` | Generators: the font, the instruments (`instruments.py`), M-VAVE's bank (to recognise it in a store from before them) |
| `tests/smoke.mjs` | Boots the browser build, plays voices, checks sound and screen |
| `tests/lcd.c` | Sends frames (`tests/frames.mjs`) through the FM-1's screen code to a panel made of memory, checks every pixel |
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
  70 % of the processor (GLO shows the load while SEL is held); above 85 % the firmware lets fewer notes sound. Not yet tried: a
  unit with the newer flash part (UC25HQ80).
- m-bootloader (https://github.com/tidelands/m-bootloader) replaces M-VAVE's bootloader in the flash. By its specification and
  our package they fit; not tried together on an FM-1 yet. Our update loader writes the app area only (0x4000 .. 0x93000), never
  the bootloader, and its MIDI mode writes the same area. The checksums it tests at every start are right in the 1.5.0 package,
  and orrery keeps its own data above that area (from 0x97000), so saving does not change them.
- The safety net is felucca-bsp's: two boots in a row that do not live two seconds end in the chip's update
  mode (UBOOT); OCT- and OCT+ held five seconds go there too; the update entry answers the installer over USB-MIDI.
  From UBOOT, felucca-bsp's `tools/fm1_rescue.py` writes M-VAVE's stock firmware back from a Mac; its current
  version accepts both flash parts (older copies only the older one).

Before the first install on a unit: install Felucca's release, enter UBOOT from it (OCT- and OCT+ held) and run
the rescue tool without `--write`: it names the flash part and saves a backup, and shows that the way out works
on that unit. Install with felucca-bsp's `tools/fm1_install.py build/fm1/orrery.fwsc`.
