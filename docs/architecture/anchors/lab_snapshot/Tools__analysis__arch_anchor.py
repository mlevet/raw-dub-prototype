"""Regression anchors for Bass V3: the sounds behind the user's strongest positive reactions, frozen with their exact settings.
  build: freeze params, notes, render conditions, audio, signatures and a snapshot of the lab sources (once; refuses to overwrite).
  check: re-render with the CURRENT lab and compare with the frozen raw render (must be bit-exact), or compare a candidate wav (e.g. a production engine render of the same notes) with the signatures.
Anchors: L130_superbe (test 39 file 1 sound 1: same as R1 with the post low-pass at 130 Hz; added 2026-12-22);
         R1_filter_only_superbe (test 38, file 1 sound 1: B params with pdW=pdG=0, post low-pass 190.9 Hz; added 2026-12-22);
         D_truth_fascinating (blind truth_protocol2, 7th section, user 2026-12-20: "grave sub assez fascinant, a creuser, me fait penser un peu a la basse de move you run");
         B_elastic_legato (blind phrase3, 2nd section, user: "tres beau facon move you run").   Audio stays local (derived from copyrighted references)."""
import os, sys, json, shutil, hashlib, subprocess, numpy as np, soundfile as sf
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); argv = sys.argv[1:]; sys.argv = sys.argv[:1]
from arch_fit import *
from arch_phrases import PHR, PhraseTarget
BASE = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/architecture_comparison'); FITS = BASE + '/measurements/fits'
ADIR = os.path.expanduser('~/Music/RawDub Analysis/bass_v2/anchors'); DOC = os.path.join(HERE, '..', '..', 'docs', 'architecture', 'anchors')
rd = lambda p: (lambda y: y if y.ndim == 1 else y[:, 0])(sf.read(p)[0]); db = lambda x: 20 * np.log10(np.asarray(x) + 1e-12)
def sha(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()
def signature(y, notes, L):
    """per-note harmonic ladder H1..H8 re H1 (median, 100-220 ms after onset), onset HF click re body, share <65 Hz, active crest, LTAS in 6 octave bands, 50 ms level contour"""
    N = 1 << 15; fr = np.fft.rfftfreq(N, 1 / SR); H = []; clk = []; low = []
    from scipy.signal import butter, sosfiltfilt
    yh = sosfiltfilt(butter(4, 400, 'high', fs=SR, output='sos'), y); sl = lambda z, a, b: np.sqrt(np.mean(z[int(a * SR):int(b * SR)] ** 2) + 1e-14)
    for q in notes:
        t = q['t'] - 1; g = q['gate']
        if g < .15 or t + .22 > L / SR or t < 0: continue
        x = y[int((t + .1) * SR):int((t + min(.22, g)) * SR)]; S = np.abs(np.fft.rfft(x * np.hanning(len(x)), N)); f0 = q['freq']
        h = [S[(fr > k * f0 * .94) & (fr < k * f0 * 1.06)].max() for k in range(1, 9)]; H.append(db(h) - db(h[0]))
        clk.append(float(db(sl(yh, t, t + .03)) - db(sl(y, t + .10, t + .22)))); P = S ** 2; low.append(float(10 * np.log10(P[fr < 65].sum() / P.sum())))
    act = np.abs(y) > 10 ** (-40 / 20) * np.abs(y).max(); S = np.abs(np.fft.rfft(y[:len(y) // 2 * 2])) ** 2; fr2 = np.fft.rfftfreq(len(y) // 2 * 2, 1 / SR)
    bands = [(20, 40), (40, 80), (80, 160), (160, 320), (320, 640), (640, 1280)]; ltas = [float(10 * np.log10(S[(fr2 >= a) & (fr2 < b)].sum() + 1e-20)) for a, b in bands]
    hop = int(.05 * SR); cont = [float(db(np.sqrt(np.mean(y[i:i + hop] ** 2)))) for i in range(0, len(y) - hop, hop)]
    return dict(ladder_H2_H8=np.median(H, 0)[1:].tolist(), n_notes=len(H), click_re_body=float(np.median(clk)), low65=float(np.median(low)), crest=float(db(np.abs(y).max()) - db(np.sqrt(np.mean(y[act] ** 2)))), ltas_db=ltas, contour_50ms=cont)
def anchors():
    out = {}
    Tt = Target('truth'); n = len(Tt.ref); out['D_truth_fascinating'] = dict(arch='D', T=Tt, n=n, params=json.load(open(f'{FITS}/truth.json'))['P2_D']['params'], raw=f'{BASE}/individual_renders/truth/protocol2/D_raw.wav',
        blind=f'{BASE}/blind/truth_protocol2_blind.wav', blind_start='0:54.96', blind_pos=7, blind_key='blind_key.json files.truth_protocol2 order[6]=D', os_=16, protocol=2, quote='grave sub assez fascinant, a creuser, me fait penser un peu a la basse de move you run',
        notes=[{k: (float(v) if isinstance(v, (int, float, np.floating)) else v) for k, v in q.items()} for q in Tt.notes], dur=float(Tt.dur))
    Tp = PhraseTarget(3); n = int(Tp.dur * SR); out['B_elastic_legato'] = dict(arch='B', T=Tp, n=n, params=json.load(open(f'{FITS}/phrase3.json'))['B']['params'], raw=f'{BASE}/original_phrases/elastic_legato/B_raw.wav',
        blind=f'{BASE}/blind/phrase3_blind.wav', blind_start='0:08.27', blind_pos=2, blind_key='blind_key.json files.phrase3 order[1]=B', os_=16, quote='tres beau facon move you run', phrase=PHR[3],
        notes=[{k: (float(v) if isinstance(v, (int, float, np.floating)) else v) for k, v in q.items()} for q in Tp.notes], dur=float(Tp.dur))
    pB = dict(json.load(open(f'{FITS}/phrase3.json'))['B']['params']); pB.update(pdW=0.0, pdG=0.0)
    out['R1_filter_only_superbe'] = dict(arch='B', T=Tp, n=n, params=pB, raw=f'{ADIR}/audio/R1_filter_only_superbe_raw.wav', blind=os.path.expanduser('~/Desktop/RawDub Blind Test 38/blind_test_38_1.wav'), blind_start='0:00.00', blind_pos=1,
        blind_key='blind_test_38_key.json files.1 order[0]=R1 (also last of file 2)', os_=16, quote='superbe (test 38, file 1; in file 2 it was the 7th and stayed the reference for power)', phrase=PHR[3],
        notes=[{k: (float(v) if isinstance(v, (int, float, np.floating)) else v) for k, v in q.items()} for q in Tp.notes], dur=float(Tp.dur))
    p130 = dict(pB); p130['lp_post_hz'] = 130.0
    out['L130_superbe'] = dict(arch='B', T=Tp, n=n, params=p130, raw=f'{ADIR}/audio/L130_superbe_raw.wav', blind=os.path.expanduser('~/Desktop/RawDub Blind Test 39/blind_test_39_1.wav'), blind_start='0:00.00', blind_pos=1,
        blind_key='blind_test_39_key.json files.1 order[0]=L130', os_=16, quote='superbe (test 39, file 1, headphones); the best cutoff of the six', phrase=PHR[3],
        notes=[{k: (float(v) if isinstance(v, (int, float, np.floating)) else v) for k, v in q.items()} for q in Tp.notes], dur=float(Tp.dur))
    for name, pid, fid, start, q in (('C_illbient_mech_roots', 2, 12, '0:08.27', "j'aime bien mais c'est illbient (test 11 file 12; also 'un peu illbient' file 5, 'illbient' file 8, same C on mechanical digital roots)"),
                                     ('C_illbient_primitive', 5, 6, '0:08.27', 'illbient assez nice (test 11 file 6, primitive heavyweight)')):
        Tc = PhraseTarget(pid); nc = int(Tc.dur * SR); pc = json.load(open(f'{FITS}/bound_phrase{pid}_C.json'))['params']
        out[name] = dict(arch='C', T=Tc, n=nc, params=pc, raw=f'{ADIR}/audio/{name}_raw.wav', blind=os.path.expanduser(f'~/Desktop/RawDub Blind Test 11/blind_test_11_{fid}.wav'), blind_start=start, blind_pos=2,
            blind_key=f'blind_test_11_key.json files.{fid} order[1]=C', os_=16, quote=q, phrase=PHR[pid], notes=[{k: (float(v) if isinstance(v, (int, float, np.floating)) else v) for k, v in x.items()} for x in Tc.notes], dur=float(Tc.dur))
    return out
def rerender(a):
    return render(a['arch'], a['T'], build_params(a['arch'], a['params']), 'anchor_' + a['arch'], os_=a['os_'])[:a['n']]
def build():
    assert not os.path.exists(ADIR + '/anchors.json'), 'anchors exist; refuse to overwrite'
    os.makedirs(ADIR + '/audio'); os.makedirs(DOC, exist_ok=True); os.makedirs(DOC + '/lab_snapshot'); meta = {}
    for name, a in anchors().items():
        y = rerender(a); old = rd(a['raw']); diff = float(db(np.abs(y - old).max())); assert diff < -120, (name, diff)
        shutil.copy(a['raw'], f'{ADIR}/audio/{name}_raw.wav'); t0 = sum(float(x) * s for x, s in zip(a['blind_start'].replace(':', ' ').split(), (60, 1)))
        z, sr = sf.read(a['blind']); seg = z[int(t0 * sr):int((t0 + a['n'] / SR) * sr)]; sf.write(f'{ADIR}/audio/{name}_as_heard_in_blind_file.wav', seg, sr, subtype='PCM_24')
        meta[name] = dict(engine_letter=a['arch'], lab='RawDubArchLab (C, D, E, F, G) / RawDubBassLab (A, B)', params=a['params'], render_call="arch_fit.render(arch, Target, build_params(arch, params), name, os_=16)[:n]; Target: " + ('Target("truth") (stem and transcription local)' if a['arch'] == 'D' else 'PhraseTarget(3)'),
            fit_file=a['raw'].split('measurements')[0] and 'measurements/fits/' + ('truth.json key P2_D' if a['arch'] == 'D' else 'phrase3.json key B'), os_=a['os_'], n_samples=a['n'], notes=a['notes'], dur_s=a['dur'], user_quote=a['quote'], where_heard=dict(file=os.path.basename(a['blind']), start=a['blind_start'], position=a['blind_pos'], key=a['blind_key']),
            reproduced_bit_exact_at_freeze_dB=diff, raw_sha256=sha(a['raw']), signature=signature(y, a['notes'], a['n']))
    json.dump(meta, open(ADIR + '/anchors.json', 'w'), indent=1, default=float)
    slim = {k: {kk: vv for kk, vv in v.items() if kk not in ('signature',) } for k, v in meta.items()}; json.dump(slim, open(DOC + '/anchors_settings.json', 'w'), indent=1, default=float)
    root = os.path.join(HERE, '..', '..'); files = ['Tools/RawDubArchLab.cpp', 'Tools/RawDubBassLab.cpp', 'Tools/analysis/arch_fit.py', 'Tools/analysis/arch_lib.py', 'Tools/analysis/lab_lib.py', 'Tools/analysis/arch_phrases.py', 'Tools/analysis/arch_assemble.py', 'Tools/analysis/arch_anchor.py']; man = {}
    for f in files: shutil.copy(f'{root}/{f}', f'{DOC}/lab_snapshot/' + f.replace('/', '__')); man[f] = sha(f'{root}/{f}')
    for b in ('build/lab/RawDubArchLab', 'build/lab/RawDubBassLab'): man[b] = sha(f'{root}/{b}'); shutil.copy(f'{root}/{b}', f'{ADIR}/' + os.path.basename(b))
    man['git_head'] = subprocess.run(['git', '-C', root, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip(); json.dump(man, open(DOC + '/lab_snapshot/MANIFEST.json', 'w'), indent=1); print('built', list(meta))
def cut_as_heard(a, name, y):
    """the section as heard in the blind file; start refined by cross-correlation with the render (+-30 ms) because the printed start times are rounded"""
    from scipy.signal import fftconvolve
    t0 = sum(float(x) * m for x, m in zip(a['blind_start'].replace(':', ' ').split(), (60, 1))); z, sr = sf.read(a['blind']); z = z if z.ndim == 1 else z[:, 0]; lo = max(0, int((t0 - .03) * sr)); hi = int((t0 + .03) * sr) + len(y)
    c = fftconvolve(z[lo:hi], y[::-1], 'valid'); i = lo + int(np.argmax(np.abs(c))); seg = z[i:i + len(y)]; cc = float(np.corrcoef(seg, y[:len(seg)])[0, 1]); assert cc > .999, (name, cc)
    sf.write(f'{ADIR}/audio/{name}_as_heard_in_blind_file.wav', seg, sr, subtype='PCM_24'); return cc, i / sr
def add(name):
    meta = json.load(open(ADIR + '/anchors.json')); assert name not in meta, 'anchor exists'; a = anchors()[name]; y = rerender(a)
    sf.write(a['raw'], y.astype(np.float32), SR, subtype='FLOAT'); cc, tstart = cut_as_heard(a, name, y); g = 1.0
    meta[name] = dict(engine_letter=a['arch'], params=a['params'], os_=a['os_'], n_samples=a['n'], notes=a['notes'], dur_s=a['dur'], user_quote=a['quote'], where_heard=dict(file=os.path.basename(a['blind']), start=a['blind_start'], position=a['blind_pos'], key=a['blind_key']),
        render_call='arch_fit.render(arch, PhraseTarget(pid), build_params(arch, params), name, os_=16)[:n]; B anchors: phrase3.json B with pdW=pdG=0 (R1: post low-pass 190.9 Hz, L130: 130 Hz); C anchors: measurements/fits/bound_phrase{2,5}_C.json (test 11 C bounded fit)', as_heard_correlation=cc, as_heard_start_s=tstart, raw_sha256=sha(a['raw']), signature=signature(y, a['notes'], a['n']))
    json.dump(meta, open(ADIR + '/anchors.json', 'w'), indent=1, default=float)
    json.dump({k: {kk: vv for kk, vv in v.items() if kk != 'signature'} for k, v in meta.items()}, open(DOC + '/anchors_settings.json', 'w'), indent=1, default=float)
    root = os.path.join(HERE, '..', '..'); shutil.copy(f'{root}/Tools/analysis/arch_anchor.py', f'{DOC}/lab_snapshot/Tools__analysis__arch_anchor.py')
    man = json.load(open(DOC + '/lab_snapshot/MANIFEST.json')); man['Tools/analysis/arch_anchor.py'] = sha(f'{root}/Tools/analysis/arch_anchor.py'); json.dump(man, open(DOC + '/lab_snapshot/MANIFEST.json', 'w'), indent=1); print('added', name, 'as-heard corr %.5f' % cc)
def recut():
    A = anchors(); meta = json.load(open(ADIR + '/anchors.json'))
    for name in ('D_truth_fascinating', 'B_elastic_legato'):
        y = rd(f'{ADIR}/audio/{name}_raw.wav'); cc, ts_ = cut_as_heard(A[name], name, y); meta[name]['as_heard_correlation'] = cc; meta[name]['as_heard_start_s'] = ts_; print('recut', name, 'corr %.5f start %.4f s' % (cc, ts_))
    json.dump(meta, open(ADIR + '/anchors.json', 'w'), indent=1, default=float)
def check(cand=None):
    meta = json.load(open(ADIR + '/anchors.json')); A = anchors(); ok = True
    for name, a in A.items():
        if cand and name not in cand: continue
        y = rerender(a); old = rd(f'{ADIR}/audio/{name}_raw.wav'); d = float(db(np.abs(y - old).max())) if len(y) == len(old) else 0.0; good = len(y) == len(old) and d < -120; ok &= good
        print(f'{name}: current lab vs frozen render: max diff {d:.1f} dB -> {"BIT-EXACT" if good else "CHANGED"}')
        if cand:
            c = rd(cand[name])[:a['n']]; s = signature(c, a['notes'], a['n']); r = meta[name]['signature']
            dl = np.array(s['ladder_H2_H8']) - np.array(r['ladder_H2_H8']); dlt = np.array(s['ltas_db']) - np.array(r['ltas_db']); dc = np.array(s['contour_50ms'][:len(r['contour_50ms'])]) - np.array(r['contour_50ms'][:len(s['contour_50ms'])])
            print(f'  candidate vs anchor signature (level-matched candidate expected): ladder H2-H8 max |d| {np.abs(dl).max():.1f} dB, LTAS max |d| {np.abs(dlt - dlt.mean()).max():.1f} dB, click {s["click_re_body"]-r["click_re_body"]:+.1f} dB, <65Hz {s["low65"]-r["low65"]:+.1f} dB, crest {s["crest"]-r["crest"]:+.1f} dB')
    print('ALL ANCHORS BIT-EXACT' if ok else 'ANCHOR CHANGED: STOP'); sys.exit(0 if ok else 1)
if __name__ == '__main__':
    if argv[:1] == ['build']: build()
    elif argv[:1] == ['recut']: recut()
    elif argv[:1] == ['add']: add(argv[1])
    elif argv[:1] == ['check']: check(dict(a.split('=', 1) for a in argv[1:]) or None)
    else: print(__doc__)
