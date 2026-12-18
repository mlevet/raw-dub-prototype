#!/usr/bin/env python3
"""Bass V2 parity audit, step 1: specs -> production renders (RawDubBassParity) + the experimental references + the Python model fed with what the
production sequencer plays.  parity_run.py OUTDIR
  OUTDIR/spec/<case>.json   OUTDIR/proj/<case>.json (playable RawDub projects)   OUTDIR/prod/<case>.wav (production engine, left channel, 44.1 kHz)
  OUTDIR/orig/<case>.wav (the experiment's own sounding segment, raw gain 0.5/A)  OUTDIR/model/<case>.wav (python model, production grid, master tanh)
"""
import json, os, re, subprocess, sys
import numpy as np
import soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parity_lib as P  # noqa: E402
import e6_lib as L  # noqa: E402

SR = L.SR
TOOL = os.path.join(P.HERE, '..', '..', 'build', 'RawDubBassParity_artefacts', 'Release', 'RawDubBassParity')
VOICE_GAIN = 0.209 * 1.9952623149688795 / 0.85          # BassVoice::voiceGain
STEP_GAIN = {'normal': 0.85, 'accent': 1.15}


def load_orig(case):
    f = P.E7_FILE[case]
    d = f'{P.BASS_V2}/E7/wav'
    raw, sr = sf.read(f'{d}/{f}_raw.wav'); assert sr == SR
    idx = open(f'{d}/INDEX.txt').read()
    m = re.search(re.escape(f + '.wav') + r'.*?raw at 0\.5/A(?: scaled ([+-][0-9.]+) dB)?', idx)
    sc = 10 ** (float(m.group(1)) / 20) if m and m.group(1) else 1.0
    notes = P.phrase()
    n = int((notes[-1]['on'] + 0.9) * SR)
    seg = raw[n + int(0.5 * SR): n + int(0.5 * SR) + n]          # [none | gap | corr | gap]: the corr segment
    return seg / sc                                              # raw gain 0.5/A restored


def model_on_grid(case, spec, info, A, os_=8, master=True, e7push=False, unity=False):
    c = P.CASES[case]
    pn, ach = info['notes'], info['achieved']
    n = int((pn[-1]['t'] + 1.6) * SR)
    t = np.arange(n) / SR
    f0 = np.full(n, pn[0]['f0']); env = np.zeros(n); gain = np.zeros(n)
    I_ = np.full(n, ach['I']); w_ = np.full(n, ach['w']); f_ = np.full(n, ach['f'])
    accent_note = [bool(x['accent']) for x in spec['notes']]
    amt_mf = spec['params'].get('AccentMetalFold', 0.0); amt_f = spec['params'].get('AccentFocus', 0.0)
    tau = spec['params'].get('AccentDecay', 150.0) / 1000.0
    last_acc = None
    for i, nt in enumerate(pn):
        a = int(round(nt['t'] * SR)); hold = nt['hold']
        b = a + int((0.003 + hold + 0.1) * SR)
        f0[a:] = nt['f0']
        e = np.ones(b - a); na, nr = int(0.003 * SR), int(0.1 * SR)
        e[:na] = 0.5 - 0.5 * np.cos(np.pi * np.arange(na) / na); e[-nr:] = 0.5 + 0.5 * np.cos(np.pi * np.arange(nr) / nr)
        env[a:b] = e
        gain[a:b] = (0.5 / A if unity else STEP_GAIN['accent' if accent_note[i] else 'normal'] * VOICE_GAIN)
        if accent_note[i]:
            last_acc = a
        # the accent push carries on until the next accent replaces it
    # accent pushes (production semantic): from each accent onset, replaced by the next accent
    acc_idx = [int(round(pn[i]['t'] * SR)) for i in range(len(pn)) if pn[i]['acc'] and (e7push or accent_note[i])]
    for k, a in enumerate(acc_idx):
        end = acc_idx[k + 1] if k + 1 < len(acc_idx) else n
        d = np.exp(-(t[a:end] - t[a]) / tau)
        if e7push:
            for k, arr in (('I', I_), ('w', w_), ('f', f_)):
                if k in c['push']:
                    arr[a:end] += c['push'][k][1] * np.exp(-(t[a:end] - t[a]) / c['push'][k][0])
        else:
            I_[a:end] += 0.25 * amt_mf * d; w_[a:end] += 0.08 * amt_mf * d; f_[a:end] += 0.20 * amt_f * d
    g = np.full(n, 0.4)
    for cv in spec.get('curves', []):
        pts = np.array(cv['points']); T = spec['length'] * info['step']
        g = np.interp(t, pts[:, 0] * T, pts[:, 1])
    Pm = L.const(n, f0=f0, b=ach['b'], g=g, w=w_, f=f_, I=I_, R=ach['R'], sig=np.full(n, ach['sig']))
    y = L.render(Pm, A, lock='corr', comp=True, focus=c['focus'], os_=os_, nquad=512)['y']
    z = y * env * gain
    return np.tanh(0.9 * z) if master else z


def main():
    out = sys.argv[1]
    for d in ('spec', 'proj', 'prod', 'orig', 'model'):
        os.makedirs(f'{out}/{d}', exist_ok=True)
    L.load_m5(f'{P.BASS_V2}/E2'); A, _ = L.A_ref()
    meta = {}
    for case in P.CASES:
        spec, info = P.make_spec(case, P.CASES[case])
        json.dump(spec, open(f'{out}/spec/{case}.json', 'w'), indent=1)
        subprocess.run([TOOL, f'{out}/spec/{case}.json', f'{out}/prod'], check=True, capture_output=True)
        os.replace(f'{out}/prod/{case}.json', f'{out}/proj/{case}.json')
        x, sr = sf.read(f'{out}/prod/{case}.wav'); sf.write(f'{out}/prod/{case}.wav', x[:, 0].astype(np.float32), sr, subtype='FLOAT')
        sf.write(f'{out}/orig/{case}.wav', load_orig(case).astype(np.float32), SR, subtype='FLOAT')
        sf.write(f'{out}/model/{case}.wav', model_on_grid(case, spec, info, A).astype(np.float32), SR, subtype='FLOAT')
        meta[case] = dict(bpm=info['bpm'], achieved=info['achieved'],
                          ui=spec['params'], notes=info['notes'])
        print(case, 'ok')
    json.dump(meta, open(f'{out}/meta.json', 'w'), indent=1, default=float)


if __name__ == '__main__':
    main()
