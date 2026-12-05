# RKS-2000XXL

Softverski instrument za Windows 11 koji vjerno oponaša rad klasičnog sampler-sekvencera
iz 90-ih (MPC2000XL arhitektura): 16 padova u 4 banke, 32 glasa, sekvencer s 96 PPQ,
LCD od 248×60 točaka i isti tijek rada kao na originalnom uređaju.

Projekt je za osobnu upotrebu. Ne sadrži originalni firmware (ROM), zvukove ni logotipe
proizvođača; sav kod, 3D model ploče i zvukovi napravljeni su od nule.

## Preuzimanje (.exe)

1. Otvorite karticu **Actions** u ovom repozitoriju.
2. Kliknite zadnji uspješan **Build Windows** (zelena kvačica).
3. Na dnu, pod **Artifacts**, preuzmite `RKS-2000XXL-windows-x64` (zip).
4. Raspakirajte i pokrenite `RKS-2000XXL.exe`. Instalacija nije potrebna.

Windows SmartScreen može upozoriti da je program nepoznat (nije digitalno potpisan):
kliknite *More info* → *Run anyway*.

## Upravljanje

| Kontrola | Miš | Tipkovnica |
|---|---|---|
| Padovi | klik (sredina pada = jači udarac) | `1234` / `QWER` / `ASDF` / `ZXCV` (gornji red = PAD 13–16) |
| DATA kotačić | povlačenje u krug ili kotačić miša | `+` / `-`, PageUp / PageDown |
| CURSOR | klik | strelice |
| SHIFT | klik | Shift |
| Numeričke tipke | klik | numerička tipkovnica |
| ENTER | klik | Enter |
| PLAY / STOP | klik | razmaknica |
| PLAY START | klik | Home |
| MAIN SCREEN | klik | Esc |
| OPEN WINDOW | klik | Tab |
| F1–F6 | klik | F1–F6 |
| Potenciometri, klizač | povlačenje gore/dolje, kotačić miša | |

- **SHIFT + numerička tipka** otvara modove (1 SONG, 2 MISC, 3 LOAD, 4 SAMPLE, 5 TRIM,
  6 PROGRAM, 7 MIXER, 8 OTHER, 9 MIDI/SYNC), kao na originalu.
- **Desni klik** na ploču otvara izbornik: audio/MIDI postavke i učitavanje WAV/AIFF zvuka na pad.
- **Povucite WAV/AIFF datoteke** mišem na pad da ih dodijelite. Više datoteka popunjava i sljedeće padove.
- Svaki spojeni MIDI kontroler automatski svira padove (kanal 1, note 35–98).

## Što radi (verzija 0.1)

- 3D ploča izrađena u Blenderu, sa sjenama; tipke, LED diode, potenciometri, DATA kotačić i klizač rade.
- LCD 248×60 s pikselnim fontom; glavni ekran (MAIN SCREEN) s poljima prema priručniku:
  Sq, Now, tempo (SEQ/MAS), Timing, Tsig, Count, Loop, Bars, Tr, ON, Pgm, S:DRUM/MIDI, Velo%.
  Unos brojeva numeričkim tipkama i ENTER (npr. tempo `1205` → 120.5).
- Sampler: 32 glasa s krađom glasova, 12 dB/okt rezonantni low-pass filtar po glasu,
  attack/decay ovojnice (Dcy md END/START), POLY/MONO/NOTE OFF, mute grupe, panorama.
- Zadana dodjela nota padovima kao na originalu (A01 = 37, A02 = 36, A03 = 42 …).
- Ugrađeni sintetizirani drum kit na banci A, pa padovi sviraju odmah.
- FULL LEVEL, 16 LEVELS (brzina udarca), PAD BANK A–D, TAP TEMPO, sat sekvencera i metronom (Count).

Plan sljedećih koraka nalazi se u [docs/ROADMAP.md](docs/ROADMAP.md).

## Izgradnja iz koda

Potrebno: CMake 3.22+ i Visual Studio 2022 (ili noviji) s C++ podrškom.

```bash
cmake -S . -B build -A x64
cmake --build build --config Release
```

JUCE 8 se preuzima automatski. Program se nalazi u `build/RKS2000XXL_artefacts/Release/`.

### 3D model ploče

Ploča se generira skriptom iz `design/layout.json` (pozicije svih kontrola):

```bash
pip install bpy
python design/blender/build_panel.py --out assets/ui --scale 2 --samples 64
```

Ista skripta radi i u Blenderu: `blender --background --python design/blender/build_panel.py -- --out assets/ui`.
Dodajte `--save-blend` da dobijete i `panel.blend` za ručno uređivanje.

## Licence

- Kod: GPL-3.0 (vidi `LICENSE`).
- JUCE: AGPL-3.0 / JUCE licenca.
- Font ploče: Liberation Sans (SIL OFL 1.1, `design/fonts/`).
- LCD font: X11 misc-fixed 6x10 (javno dobro).
