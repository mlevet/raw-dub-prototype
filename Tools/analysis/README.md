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
