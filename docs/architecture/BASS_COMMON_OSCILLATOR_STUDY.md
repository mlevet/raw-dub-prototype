# Étude de l'oscillateur commun C et D (laboratoire, sans changement de production)

Statut: étude de laboratoire, 2026-12-20. Aucun changement de DSP de production, d'interface, de format de projet ni de référence « golden ». Aucun audio de référence ni dérivé de référence dans ce dépôt: les rendus et les clés d'écoute sont locaux (`~/Music/RawDub Analysis/…`, `~/Desktop/RawDub Blind Test N`).

Étiquettes: [S] Sheet DSP, [D] mesuré ou dérivé, [X] expérimental (écoute), [H] hypothèse.

## 1. Question

C (triangle ↔ carré, filtre TPT à deux pôles) et D (scie ou carré avec harmoniques paires réglables, même filtre) peuvent-elles partager une formulation d'oscillateur commune, avec un contrôle continu des harmoniques paires et de la forme spectrale, sans perdre leur identité sonore?

## 2. Sources

Règle de source: le Sheet DSP seul [S]. `dsp-bible.md`, § « Classical spectra and antialiasing »: un saut donne des coefficients en O(1/k), une dérivée discontinue en O(1/k²). Une scie contient tous les harmoniques en 1/k, un carré symétrique les impairs, un triangle les impairs en 1/k² avec signes alternés. Le repli est mesuré, pas supposé (OSC-BANDLIMIT-001). Séparation source / trajectoires / transformation / contrôle (SYN-CLASSIC-PARAM-001, SYN-UNIT-GENERATOR-001).

## 3. Formulation commune [D]

`x = triG · triangle + sq3G · carré + evG · E`, où `E = ½(scie(p) + scie(p+½))` est la partie paire de la scie.

- C: `triG = 1 − mixC`, `sq3G = 0,8·mixC`, `evG = 0`.
- D: `sq3G = −0,5`, `evG = evenGain` (0,1 dans les ajustements bornés).
- Vérification: avec les mêmes filtres et le verrou du fondamental, la sortie coïncide avec celles de C et de D d'origine (corrélation 1,00000, deux phrases).
- Paramètres du laboratoire: `wave3`, `triG`, `sq3G`, `evG` dans `Tools/RawDubArchLab.cpp` (non-production).

## 4. Où vit l'identité [D]

Matrice onde × (filtre + enveloppe), fondamental verrouillé, deux phrases.

- Les harmoniques paires viennent uniquement de l'onde (H2: 69 dB d'écart contre 1 dB sur octave dialogue).
- Le reste est partagé: sur octave dialogue l'onde pèse plus pour le centre de gravité et l'attaque; sur primitive heavyweight c'est le filtre et l'enveloppe (couleur H3–H5, centre de gravité), et l'attaque lente de C vient pour moitié de chacun.
- Chemin continu C → D: avec la polarité du carré telle quelle, le gain s'annule à mi-chemin et le spectre a un trou (H3 −50 dB, H5 −75 dB sur primitive heavyweight). Avec la polarité alignée le chemin est monotone pour H2, H3, H5 et le centre de gravité, mais l'extrémité D n'a plus la même attaque (36 ms contre 15 ms). Retrouver exactement C et D aux extrémités et avoir un chemin régulier demande un quatrième paramètre (phase ou polarité continue, ou pente spectrale en phase). Non étudié.

## 5. Écoutes (un auditeur, casque, phrases courtes) [X]

Protocole: carré latin, chauffe non jugée, niveau égalisé sur l'énergie active (sans limiteur), clés hors des dossiers d'écoute. Biais de première position connu (voir mémoire): les verdicts isolés en position 2 ne sont pas comptés comme preuve.

| Test | Contenu | Résultat |
|---|---|---|
| 13 | C, milieu du chemin, D (primitive heavyweight) | D reconnu comme « plus proche d'une basse dub » à trois positions; C et le milieu groupés: « gros impact, kick techno » |
| 14 | C et D avec balayage de filtre échangé (20 ms ↔ 108,6 ms) | Le kick suit la durée du balayage dans les deux fichiers; l'onde donne la couleur (techno, funky, illbient) |
| 15 | D, balayage 20 / 50 / 108,6 ms | 108,6 ms: kick 3/3; 50 ms: attaque puissante sans kick 2/3; 20 ms: pas de kick net |
| 16 | D, balayage 65 / 80 / 95 ms | Kick présent partout, écarts mineurs et incohérents; seuil entre 50 et 65 ms, effet de type interrupteur |
| 17 | Onde (C ou D) × coupure (C ou D), balayage 20 ms | Kick seulement avec onde de C + coupure de D (attaque la plus lente, 40 ms), stable; énergie contradictoire entre fichiers |
| 18 | D, coupure 100 / 127 / 160 Hz | 100 Hz éteint 3/3; 160 Hz moins net 3/3; 127 Hz contradictoire; pas d'axe d'énergie propre |
| 19 | D, harmoniques paires 0 / 0,1 / 0,3 (sans octave) | Pas d'effet de timbre stable: un fichier « pareil », un fichier favorable au 0, un favorable au 0,1 en position 2 |

## 6. Conclusions et limites

1. [D][X] C et D se décrivent exactement par trois gains d'onde, mais l'onde seule ne porte pas leur identité.
2. [X] La durée du balayage de filtre est l'axe d'articulation: 20–50 ms donne une attaque puissante sans kick (basse dub), au-delà de 65 ms un kick « illbient ». La transition est étroite (50–65 ms): un curseur linéaire gaspillerait sa course; un interrupteur ou une courbe concentrée sur 40–70 ms serait plus adapté.
3. [X] La coupure du filtre n'est pas un axe d'énergie: elle règle un compromis netteté/ouverture (100 Hz trop éteint, 160 Hz moins net, 127 Hz par défaut).
4. [X] Les harmoniques paires n'ont pas d'effet de timbre stable sur une phrase sans octave. Leur rôle utile est la netteté mélodique sur les phrases en octaves (tests antérieurs 8–10: carré préféré dans 5 cas sur 6). [H] L'énergie de D reste inexpliquée par la coupure et par les harmoniques paires; l'attaque et la forme de l'onde (triangle contre carré) sont les causes restantes.
5. Limites: un auditeur, une à deux phrases, un réglage de base par architecture, fondamental verrouillé (non testé en legato), pas de test en contexte (batterie, mix), vocabulaire variable d'un fichier à l'autre (on retient présent/absent, pas les mots).

## 7. Suites possibles (non lancées)

- Quatrième paramètre pour un chemin régulier sans perte aux extrémités (polarité ou phase continue, ou synthèse additive à pente spectrale, après relecture de SYN-ADD-001).
- Test du balayage et des harmoniques paires sur octave dialogue.
- Retour aux références avec la durée de balayage comme contrôle.
