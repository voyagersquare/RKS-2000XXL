# Plan razvoja

Redoslijed prati priručnik originalnog uređaja (poglavlja 3–12).

## 0.1 — temelj (gotovo)
- [x] 3D ploča (Blender), raspored kontrola u `design/layout.json`
- [x] Windows build preko GitHub Actions
- [x] Sampler engine: 32 glasa, filtar, ovojnice, overlap, mute grupe
- [x] LCD 248×60 + MAIN SCREEN s poljima i unosom brojeva
- [x] Padovi (miš, tipkovnica, MIDI), banke, FULL LEVEL, 16 LEVELS (velocity), TAP TEMPO
- [x] Sat sekvencera (96 PPQ), PLAY / PLAY START / STOP, Loop, Bars, metronom

## 0.2 — sekvencer
- [ ] Snimanje padova u drum track (REC, OVERDUB), timing correct (kvantizacija), swing
- [ ] Reprodukcija 64 tracka, MUTE / SOLO, UNDO SEQ, ERASE
- [ ] Prozori: Sequence, Tempo Change, Time Correct, Count/Metronome, Track
- [ ] Count-in, NOTE REPEAT, NEXT SEQ, STEP EDIT, EDIT SEQUENCE (F1/F2)
- [ ] Locate (GO TO, STEP < >, BAR << >>) prema priručniku

## 0.3 — zvukovi i programi
- [ ] PROGRAM mode (SHIFT+6): Pgm/Note/pad assign, Tune, Attack, Decay, Dcy md, Filter, Velo → ...
- [ ] Mute assign (2 note po noti), SIMULT / VEL SW / DCY SW
- [ ] TRIM mode (SHIFT+5): start/end/loop, zone, chop (slice), edit funkcije
- [ ] SAMPLE mode (SHIFT+4): snimanje s audio ulaza, threshold, mono/stereo
- [ ] NOTE VARIATION klizač i AFTER (tune / decay / attack / filter)
- [ ] 16 LEVELS: NOTE VAR tipovi (TUNING, DECAY, ATTACK, FILTER) i Assign prozor

## 0.4 — miješanje i efekti
- [ ] MIXER (SHIFT+7): level, pan, FX send, stereo/individual izlazi
- [ ] Efekti po uzoru na EB16: 2× multi-FX (distortion, EQ, modulation, delay) + 2× reverb

## 0.5 — datoteke
- [ ] LOAD / SAVE (SHIFT+3, SHIFT+ENTER): .SND, .PGM, .SEQ, .ALL, .APS (kompatibilni formati)
- [ ] Uvoz/izvoz WAV, MIDI datoteka (.MID)
- [ ] SONG mode (SHIFT+1): 20 pjesama × 250 koraka
- [ ] MIDI/SYNC (SHIFT+9): MIDI clock, MTC, MMC; MIDI izlaz po tracku

## Kasnije
- [ ] Resample / bit-reduce / time-stretch (offline DSP alati)
- [ ] Opcionalni "vintage" način: 16-bitni izlaz i interpolacija kao na hardveru
- [ ] Skaliranje prozora i prikaz preko cijelog zaslona
