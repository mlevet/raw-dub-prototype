"""Desktop 'RawDub Blind Listening' package: blind reference comparisons (Protocol 2, bass only) and blind phrase comparisons + neutral INDEX.txt. The key stays in answer_key/."""
import os, sys, json, shutil
import soundfile as sf
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); OUT = os.path.expanduser('~/Desktop/RawDub Blind Listening')
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)
key = json.load(open(f'{BASE}/answer_key/blind_key.json'))['files']
NAMES = {'truth': 'Truth Dub', 'warming': 'Dub Warming', 'heights': 'Higher Heights', 'kitachi': 'Kitachi In Dub', 'highrise': 'High Rise Vibrations'}
PH = {1: 'deep_foundation', 2: 'mechanical_digital_roots', 3: 'elastic_legato', 4: 'octave_dialogue', 5: 'primitive_heavyweight'}
PHD = {1: 'two notes, long sustain, silence', 2: 'short detached syncopated notes and precise rests', 3: 'a connected phrase through several pitches', 4: 'alternation between low and upper registers', 5: 'slow, sparse, heavy phrasing'}
L = ['RawDub Blind Listening', '', 'Ten files. In every file one second of silence separates the sections. Within a file all sections play exactly the same notes and timing; they differ only in how the bass is made.',
     'Nothing in the filenames, the file metadata or this guide tells you which section is which. The key is kept elsewhere and will be opened only after you have sent your verdicts.', '',
     'How to listen: the same level-matching rule was applied to every section (average level of the sounding part), no limiter and no normalisation of individual sections. If a file needs more or less volume, change it once for the whole file.',
     'Reference files: section "Reference" is the original bass stem (from a separation of the recording; it can contain small artefacts). Candidates 1-7 then follow in a random order.',
     'Phrase files: seven candidates, no reference. The phrases are deliberately minimal; judge the sound of two or three notes, not the arrangement.',
     'Suggested verdicts per file: rank the seven candidates, mark any that you would keep, and note what you hear (weight, clarity, articulation, character, anything unpleasant).', '']
for k, nm in NAMES.items():
    src = f'{BASE}/blind/{k}_protocol2_blind.wav'; dst = f'blind_{k}.wav'; shutil.copy(src, f'{OUT}/{dst}')
    st = key[f'{k}_protocol2']['start_times']; d = sf.info(src).duration
    L += [f'{dst}  ({nm}, {d:.0f} s)', f'  Reference    {st[0]}'] + [f'  Candidate {i}  {st[i]}' for i in range(1, 8)] + ['']
for p in range(1, 6):
    src = f'{BASE}/blind/phrase{p}_blind.wav'; dst = f'blind_phrase_{p}_{PH[p]}.wav'; shutil.copy(src, f'{OUT}/{dst}'); st = key[f'phrase{p}']['start_times']; d = sf.info(src).duration
    L += [f'{dst}  (phrase {p}: {PHD[p]}, {d:.0f} s)'] + [f'  Candidate {i + 1}  {st[i]}' for i in range(7)] + ['']
open(f'{OUT}/INDEX.txt', 'w').write('\n'.join(L)); print(os.listdir(OUT))
