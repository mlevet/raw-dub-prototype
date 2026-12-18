# Bass V2: handoff for the production phase (fresh Claude Code session)

Written 2026-12-18, at the end of B0. Supersedes `BASS_V2_HANDOFF.md` §5 to §6 and §9 (its §1 to §4, §7, §8 about Phase A still hold).
**No production code exists.** `Source/` is unchanged. The user must approve `BASS_V2_PRODUCTION_PLAN.md` before any stage starts.

## State

- Branch `bass/b0-e1-e2-grit` (local, not pushed, stacked on `main` at `18fd3cc`): experiment scripts and these documents only. `Tools/check.sh` passes.
- Documents, in reading order: `BASS_V2_EXPERIMENT_FINDINGS.md` (results, frozen decisions, open issues), `BASS_V2_PRODUCTION_PLAN.md` (architecture, mappings, lock, 8x, gain, DRAW, integration, tests, stages P0 to P7, decisions D1 to D11), then the assessment and the Phase A handoff for the code facts.
- Offline prototype: `Tools/analysis/e6_lib.py` (voice model: `render(P, A, lock='corr', comp=True, focus='vps_full', os_=8)`), experiments `e1` to `e10`, `e9_gallery.py`, `e9b_patterns.py`. Run with `~/.venvs/rawdub-analysis/bin/python`. Listening files and logs: `~/Music/RawDub Analysis/bass_v2/` (E1 to E10, E9b; `E9b/wav/PATTERNS.txt` documents the three patterns).
- Demo drum one-shots for E9 were cut from dry solo renders in a session scratch folder; regenerate with `RAWDUB_DEMO_DRY=1 RAWDUB_DEMO_SOLO=kick|hihat|perc RawDubDemo <style> out.json --render out.wav seconds` (kick and hi-hat from `steppers-machines`, rimshot from the Perc voice of `steppers`).

## Rules that still apply

Stacked branches, `Tools/check.sh` before every commit, never merge, never push without being told, never re-record goldens without consent, wait for the user after each stage, keep the interface radically simple (no engine selector, no oversampling selector, no visible Sub Lock), no hidden limiter, pumping or dynamic gain compensation, the DSP Integration Sheet (`~/Downloads/DSP_Integration_Sheet_2026-08-15`) is the only DSP authority (label derived/tested/pending), the user's name and email stay out of external requests.

## What not to redo

E1 to E10 are done. Do not re-run research on Grit options, Focus candidates, lock variants, oversampling factors or the pre-shaper lowpass (dropped). Not available: the Salvation WAV (the user will supply it; E10 used Nomadix and Solomon And Sheba).

## First steps in the new session

1. Read the three documents; `git status`, `git log --oneline -12`; confirm the branch and that `Tools/check.sh` passes.
2. Ask the user for decisions D1 to D11 (plan §10), starting with D1 (accents), D3 (infrasonic criterion), D6 (gain), D4/D5 (latency, sample rates).
3. Propose and, once approved, start P1 (optimised C++ benchmark outside the app); only after its verdict P2 (parameter table, format v3, `BassVoice` skeleton).

## Paste into the fresh session

> Raw Dub, Phase B production (Bass V2). The offline experiments are finished and the musical architecture is frozen. Read
> `docs/architecture/BASS_V2_HANDOFF_PRODUCTION.md`, then `BASS_V2_EXPERIMENT_FINDINGS.md` and `BASS_V2_PRODUCTION_PLAN.md`.
> Run `git status`, `git log --oneline -12` and `Tools/check.sh`. Do not change `Source/`. Ask me for the open decisions D1 to D11,
> then propose the first stage for my approval. Follow the protocol: stacked branches, check.sh before every commit, never merge,
> never push or re-record goldens without my consent, wait for me after each stage.
