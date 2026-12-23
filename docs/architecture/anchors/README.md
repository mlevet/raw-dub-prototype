# Regression anchors for Bass V3 (frozen 2026-12-22)

The listener asked that the sounds behind his strongest positive reactions never be lost while the engines are redesigned.

| Anchor | Engine (lab) | Where it was heard | Listener's words |
|---|---|---|---|
| `C_illbient_mech_roots` | C (triangle/square subtractive), test 11 bounded fit of phrase 2 (`bound_phrase2_C.json`) | blind test 11, files 5, 8, 12 (same C, mechanical digital roots), 2026-12-20 | "un peu illbient", "illbient", "j'aime bien mais c'est illbient" |
| `C_illbient_primitive` | C, test 11 bounded fit of phrase 5 (`bound_phrase5_C.json`) | blind test 11, file 6, sound 2 | "illbient assez nice" |
| `L130_superbe` | same as R1 with the post low-pass at 130 Hz (the best of six cutoffs) | blind test 39, file 1 sound 1, headphones, 2026-12-22 | "superbe" |
| `R1_filter_only_superbe` | B params with the per-octave part off (pdW = pdG = 0) and the post low-pass 190.9 Hz on | blind test 38, file 1 sound 1 (also last in file 2), 2026-12-22 | "superbe" |
| `D_truth_fascinating` | D, saw/pulse subtractive, lab arch 4, fit P2_D of Truth | blind_truth_protocol2, 7th section (0:54.96), 2026-12-20 | "grave sub assez fascinant, à creuser, me fait penser un peu à la basse de Move You Run" (also D "massif et convaincant" on deep foundation) |
| `B_elastic_legato` | B = A + Register (pdW, pdG, post low-pass, envelope), fit of phrase 3 | blind_phrase3, 2nd section (0:08.27), 2026-12-20 | "très beau façon Move You Run" |

The as-heard sections are cut with the start refined by cross-correlation (printed start times are rounded to 10 ms).

Frozen: exact parameters and note lists (`anchors_settings.json`), render conditions (oversampling 16), the raw float renders, the sections exactly as in the blind files (correlation 0.9998 with the raw render, 8 ms fades), a signature (harmonic ladder, click, < 65 Hz share, crest, octave-band LTAS, 50 ms level contour), the lab sources and scripts (`lab_snapshot/`, with sha256 and the git HEAD; the lab sources are untracked in git) and the two lab binaries. Audio and binaries: `~/Music/RawDub Analysis/bass_v2/anchors/` (local only; derived from copyrighted references). The lab reproduces both sounds bit-exactly (difference below -240 dB) at the time of freezing.

## Rules during the redesign
1. **Lab gate (every change to the lab or Python tools):** `~/.venvs/rawdub-analysis/bin/python -I Tools/analysis/arch_anchor.py check` must print ALL ANCHORS BIT-EXACT; otherwise stop.
2. **Production gate (every engine ported):** render the anchor's notes with the same settings through RawDubBassParity, level-match, then `arch_anchor.py check D_truth_fascinating=<wav>` (or `B_elastic_legato=<wav>`). Proposed numeric tolerances for the port, to be confirmed by listening: ladder H2-H8 within 1.5 dB, octave-band LTAS shape within 2 dB, level contour within 1.5 dB, click within 3 dB, share < 65 Hz within 1 dB, crest within 1.5 dB.
3. **Listening gate (user):** at each milestone, a blind comparison of the anchor against the production port of the same sound; the user decides, the numbers do not.
4. B anchor = A with Register on: the production Register must reproduce `B_elastic_legato` from the same parameters (Weight, Grit, Fold, Focus, Metal, MetalRatio, pdW, pdG, post low-pass 190.9 Hz, envelope, glide 70 ms).
5. Improving an engine may change its other presets, never these anchors; if an improvement does change an anchor sound, it becomes a new named variant and the anchor stays selectable (preset or lab setting).
