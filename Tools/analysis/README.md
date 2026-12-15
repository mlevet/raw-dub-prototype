# Sound analysis tools

Measure the reference tracks and RawDub's own output with the same
yardsticks. Targets and findings live in `REFERENCE_MEASUREMENTS.txt`;
the roadmap that uses them is `SOUND_PLAN.txt` (both at the repo root).

## Setup (once)

No ffmpeg/sox needed - librosa decodes MP3 through libsndfile.

```sh
python3 -m venv ~/.venvs/rawdub-analysis
~/.venvs/rawdub-analysis/bin/pip install -r Tools/analysis/requirements.txt
```

## Measure a reference track

```sh
PY=~/.venvs/rawdub-analysis/bin/python
$PY Tools/analysis/rawdub_analysis.py overview "ref.mp3"
$PY Tools/analysis/rawdub_analysis.py kick     "ref.mp3" --export ref_kick.wav
$PY Tools/analysis/rawdub_analysis.py bass     "ref.mp3" --start 160 --dur 30 --bpm 76
$PY Tools/analysis/rawdub_analysis.py skank    "ref.mp3" --start 77 --dur 77
$PY Tools/analysis/rawdub_analysis.py delay    "ref.mp3" --start 270 --dur 39 --bpm 148.7
$PY Tools/analysis/rawdub_analysis.py percs    "ref.mp3" --start 60 --dur 90 --bpm 129
$PY Tools/analysis/rawdub_analysis.py lead     "ref.mp3" --start 60 --dur 90
```

Pick `--start/--dur` on a section where the part you care about plays
(use `overview`'s structure table to find it), and pass the real tempo:
`overview`'s tempo candidates can be fooled by triplet feels, the kick
spacing printed by `kick` is a better check.

## Measure RawDub

Build the `RawDubRender` target (it is part of the normal CMake build),
render the instrument, then measure the WAV with the same subcommand:

```sh
R=build/RawDubRender_artefacts/RawDubRender
$R kick /tmp/kick.wav --pattern x............... --loops 8 tune=55 decay=150
$PY Tools/analysis/rawdub_analysis.py kick /tmp/kick.wav

$R bass /tmp/bass.wav --pattern x............... --loops 1 --tail 2 length=1500
$PY Tools/analysis/rawdub_analysis.py tone /tmp/bass.wav
```

Run `RawDubRender` without arguments to list each instrument's params.
Use sparse patterns when measuring decay: the kick analysis window is
600 ms, so hits closer than that overlap the measured tail.

## Fit a kick preset to a reference

`fit_kick.py` searches RawDub's kick params (differential evolution over
RawDubRender renders) for the closest match to an averaged reference hit,
using the same `kick_features()` measures. The factory presets in
`Source/InstrumentPreset.h` came from it.

```sh
$PY Tools/analysis/rawdub_analysis.py kick "ref.mp3" --save-hit ref_kick.npy
$PY Tools/analysis/fit_kick.py ref_kick.npy --render build/RawDubRender_artefacts/RawDubRender
# hold some params fixed:  --fix tune=57 asym=0
```

A distance near 0 means every measured feature matches; the printed table
shows where it doesn't. Treat the result as a starting point for
listening, not as the answer - features past ~90 ms on reference kicks
still carry bass residue.

## Project-format tests

`RawDubTests` (CMake target) checks things that need no GUI, e.g. that a
project saved before the layered kick loads as the same sound:

```sh
cmake --build build --target RawDubTests && build/RawDubTests_artefacts/RawDubTests
```

## Study a reference's arrangement and grid

Separate the track into stems with Demucs, **on CPU** (on Apple MPS,
demucs 4.1 wrote stems ~24 dB too quiet that did not sum back):

```sh
$PY -m demucs -d cpu -o stems "track.wav"     # -> stems/htdemucs/track/{bass,drums,other,vocals}.wav
$PY Tools/analysis/arrangement_map.py stems/htdemucs/track          # who plays when
$PY Tools/analysis/step_fold.py stems/htdemucs/track/drums.wav --bpm 148.9 --start 20.5 --end 58
```

`step_fold.py` is a sketch to check by ear: the downbeat and phase are
guesses (`--shift`, `--phase`), and a wrong one moves every hit.
