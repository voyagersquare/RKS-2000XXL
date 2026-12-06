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
| Padovi | klik (sredina pada = jači udarac) | `1234` / `QWER` / `ASDF` / `YXCV` (gornji red = PAD 13–16) |
| PAD BANK − / + | klik | `Š` / `Đ` |
| FULL LEVEL / 16 LEVELS | klik | `Č` / `Ć` |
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
| REC / OVERDUB | klik | F9 / F10 |
| UNDO SEQ | klik | F11 ili `Ž` |
| NOTE REPEAT (TAP TEMPO) | držite tipku mišem | držite `N` |
| ERASE | klik (uključi/isključi tijekom reprodukcije) | držite Delete ili Backspace |
| Potenciometri, klizač | povlačenje gore/dolje, kotačić miša | |

- Tipke se čitaju **po položaju**, pa radi i hrvatski raspored (Y/Z zamijenjeni) i engleski: na engleskoj
  tipkovnici su to `Z`, `[`, `]`, `;`, `'`, `\`.
- **Imena** (sekvence, tracka, zvuka): kursor na polje `Sq:` ili `Tr:` pa **OPEN WINDOW** (Tab). Tipkajte
  ime na tipkovnici (i Č Ć Ž Đ Š) ili kao na originalu: padovi (slova na padovima), DATA kotačić,
  16 LEVELS = razmak, FULL LEVEL = mala/velika slova, F5 ENTER sprema, F4 CANCEL odustaje.
- **SHIFT + numerička tipka** otvara modove (1 SONG, 2 MISC, 3 LOAD, 4 SAMPLE, 5 TRIM,
  6 PROGRAM, 7 MIXER, 8 OTHER, 9 MIDI/SYNC), kao na originalu. Radi i sa Shift + tipka na
  numeričkoj tipkovnici računala: numerička tipkovnica uvijek daje brojeve (i bez NUM LOCK-a),
  a CURSOR su strelice.
- **Desni klik na pad** otvara odabir zvuka za taj pad: svaka datoteka se presluša čim je odabrana
  (ili tipkom Preslušaj / razmaknicom), Enter ili dvoklik je učita na pad. Drugdje desni klik ne radi ništa.
- **Padovi svijetle** kad se njihova nota okida: udarac po padu, MIDI ulaz i snimljena sekvenca dok svira.
- **Povucite WAV/AIFF datoteke** mišem na pad da ih dodijelite. Više datoteka popunjava i sljedeće padove.
- Svaki spojeni MIDI kontroler automatski svira padove (kanal 1, note 35–98).

## Izbornik Datoteka

| Stavka | Prečac | Što radi |
|---|---|---|
| Novi projekt | Ctrl+N | prazna memorija, bez zvukova (pita za spremanje promjena) |
| Otvori projekt… / Nedavni projekti | Ctrl+O | učitava `.rksp` projekt |
| Spremi projekt / Spremi kao… | Ctrl+S / Ctrl+Shift+S | sprema sve: zvukove, 24 programa, 99 sekvenci, postavke |
| Uvezi zvuk na pad… | Ctrl+I | WAV/AIFF/FLAC na zadnji udareni pad |
| Izvezi sve zvukove (WAV)… | Ctrl+E | sve zvukove iz memorije kao WAV datoteke u odabranu mapu |
| Sampling – snimanje s PC-a | Ctrl+R | otvara SAMPLE ekran (isto što SHIFT + 4) |
| Audio postavke (ASIO / WASAPI)… | Ctrl+, | zvučna kartica, ulazi, izlazi, frekvencija, buffer; ASIO kontrolna ploča |
| MPC disk (mapa za LOAD / SAVE)… | | mapa koja služi kao disk MPC-a (.SND .PGM .APS .MID .ALL) |
| MIDI postavke… | Ctrl+M | MIDI ulazi i MIDI OUT A / B |
| Izlaz | Alt+F4 | pita za spremanje promjena |

Projekt (`.rksp`) je obična zip datoteka: `project.xml` + zvukovi kao WAV (24-bit), pa se zvukovi
mogu izvaditi i bilo kojim zip programom. Projekti se po defaultu spremaju u `Dokumenti\RKS-2000XXL`.

**ASIO:** u Audio postavkama odaberite *ASIO* kao tip uređaja i svoj ASIO driver (zvučna kartica ili
ASIO4ALL). Manji buffer = manje kašnjenje padova.

**MIDI OUT:** na MAIN ekranu polje iza `S:DRUM1` je MIDI kanal tracka (`OFF`, `1A`–`16A`, `1B`–`16B`).
Track s kanalom svira i unutarnji sampler i šalje note na MIDI OUT A ili B (vanjski synth, drugi program).

## Sampling (snimanje zvuka)

**SHIFT + 4** (ili Ctrl+R) otvara SAMPLE ekran kao na originalu:

- **Input:** `ANALOG` = ulazi 1/2 zvučne kartice, `DIGITAL` = ulazi 3/4, `PC MIX` = **zvuk koji PC upravo
  svira** (YouTube, Spotify, drugi program, sam RKS…) – snima se izravno, bez kabela.
- **Mode:** STEREO / MONO L / MONO R. **Monitor:** L/R čuje se ulaz (kod PC MIX uvijek isključen, da nema povratne veze).
- **Threshold:** razina na kojoj snimanje kreće (-64 = odmah). **Time:** duljina u sekundama. **Pre-rec:** koliko ms prije praga se zadržava.
- **REC GAIN** potenciometar podešava jačinu ulaza; LEFT/RIGHT metri pokazuju razinu, crtica je prag, a vršna razina ostaje do **F1 RESET PEAK**.
- **F6 RECORD** čeka signal (F6 START kreće odmah, F5 CANCEL), tijekom snimanja **F6 STOP**.
- Zatim prozor **KEEP or RETRY**: ime zvuka (DATA kotač ili pad otvara prozor za ime), *Assign to note*
  (kotač ili udarac pada bira notu/pad), **F4 PLAY** preslušava, **F5 KEEP** sprema zvuk i stavlja ga na pad, **F2 RETRY** odbacuje.

Za ulaz mikrofona/linije Windows mora dopustiti programima pristup mikrofonu
(Postavke → Privatnost → Mikrofon → *Dopusti aplikacijama za stolna računala*).

## Instalacija

Svaki build na GitHubu daje dvije datoteke:
- **RKS-2000XXL-Setup-x.y.z** - instalacijski program (preporučeno). Instalira u Program Files
  (ili samo za trenutnog korisnika, bez administratorskih ovlasti), napravi prečac u izborniku
  Start i po želji na radnoj površini, poveže projekte `.rksp` s programom (dvoklik otvara
  projekt) i doda program u Postavke → Aplikacije, odakle se može ukloniti.
- **RKS-2000XXL-windows-x64** - sam program (.exe) bez instalacije.

Potpisivanje programa (da Windows ne javlja "Nepoznati izdavač") opisano je u
[docs/POTPISIVANJE.md](docs/POTPISIVANJE.md).

## Snimanje sekvenci

1. Na glavnom ekranu odaberite **Bars:** (duljinu sekvence) i po želji **Count: ON** (metronom i jedan takt odbrojavanja).
2. Kliknite **REC** (LED treperi), zatim **PLAY START**. Na originalu se REC drži dok se pritišće PLAY; ovdje je dovoljno kliknuti jedno pa drugo.
3. Svirajte padove. Note se poravnavaju prema **Timing:** (npr. 1/16).
4. Kad je **Loop: ON**, REC se nakon prvog prolaza sam prebacuje u **OVERDUB**, pa možete dodavati nove zvukove.
5. **STOP** zaustavlja snimanje. **UNDO SEQ** (LED svijetli) vraća stanje prije zadnjeg snimanja; ponovni pritisak vraća snimku.
6. **OVERDUB** + **PLAY** dodaje note bez brisanja postojećih. **REC** briše stare note na tracku dok prelazi preko njih.
7. Brisanje dok svira: uključite **ERASE** (ili držite Delete) i držite pad čije note želite obrisati.
8. **NOTE REPEAT**: tijekom reprodukcije držite TAP TEMPO (ili `N`) i pad; nota se ponavlja prema Timing vrijednosti.

## Što radi

- 3D ploča izrađena u Blenderu, sa sjenama; tipke, LED diode, potenciometri, DATA kotačić i klizač rade.
- LCD 248×60 s pikselnim fontom; glavni ekran (MAIN SCREEN) s poljima prema priručniku:
  Sq, Now, tempo (SEQ/MAS), Timing, Tsig, Count, Loop, Bars, Tr, ON, Pgm, S:DRUM/MIDI, Velo%.
  Unos brojeva numeričkim tipkama i ENTER (npr. tempo `1205` → 120.5).
- Sampler: 32 glasa s krađom glasova, 12 dB/okt rezonantni low-pass filtar po glasu,
  attack/decay ovojnice (Dcy md END/START), POLY/MONO/NOTE OFF, Mute Assign, panorama.
- Zadana dodjela nota padovima kao na originalu (A01 = 37, A02 = 36, A03 = 42 …).
- Program se pokreće prazan, kao instrument nakon uključivanja: bez zvukova i bez preseta. Zvukovi se
  učitavaju preko LOAD (SHIFT + 3), sampliraju (SHIFT + 4) ili uvoze (Ctrl+I).
- FULL LEVEL, 16 LEVELS, PAD BANK A–D, TAP TEMPO.
- **Sekvencer (v0.2):** 99 sekvenci × 64 tracka, 96 PPQ, REC/OVERDUB, timing correct, count-in,
  automatski OVERDUB u petlji, produživanje taktova pri snimanju bez petlje, NOTE REPEAT,
  ERASE u stvarnom vremenu, UNDO SEQ, STEP < > (SHIFT = prethodni/sljedeći događaj), BAR << >> (SHIFT = početak/kraj),
  Velo% i ON:YES/NO po tracku, S:DRUM1–4 po tracku, MIDI OUT A/B po tracku.
- **STEP EDIT** (F1 na glavnom ekranu): događaji na poziciji Now:, uređivanje N/Tun/D/V kotačem,
  unos nota padovima korak po korak (Auto step increment, trajanje AS PLAYED ili TC VALUE %),
  TC, COPY, DELETE, INSERT, PASTE, PLAY; OPEN WINDOW = Step Edit Options.
- **EDIT** (F2): EVENTS (COPY / DURATION / VELOCITY), BARS (umetanje kopije taktova),
  TrMOVE (premještanje tracka), USER (postavke novih sekvenci).
- **TRACK MUTE**, **SOLO**, **NEXT SEQ** (ulančavanje, SUDDEN, PAD), **Timing Correct** prozor sa swingom.
- **v1.0 — prozori sekvencera:**
  - **Count/Metronome** (OPEN WINDOW na Count:): Count in OFF / REC ONLY / REC+PLAY, Rate (1/4 … 1/32(3)),
    In play / In rec, **Wait for key** (snimanje počinje prvim udarcem pada); F2 SOUND: klik ili padovi
    DRUM 1–4 (naglašeni i obični udarac, jačina), glasnoća.
  - **Change Tsig** (OPEN WINDOW na Tsig:): svaki takt može imati svoju mjeru (npr. 3/4, 7/8); kraći takt
    gubi note iza novog kraja, a sljedeći taktovi se pomiču.
  - **Tempo Change** (OPEN WINDOW na tempu): uključi/isključi, početni tempo, popis promjena tempa
    (takt.doba.klok, postotak), F2 ADD, F3 DELETE.
  - **ERASE** (kad sekvencer stoji): brisanje u rasponu vremena, jedan ili svi trackovi, ALL EVENTS /
    ALL EXCEPT / ONLY ERASE, određena nota (udarite pad).
  - **SONG Now:** kotačićem se pomiče po taktovima cijele pjesme.
  - **MIXER Record mix changes: YES**: pomaci levela i panorame na STEREO MIX stranici tijekom snimanja
    upisuju se u sekvencu i ponavljaju pri reprodukciji.
  - **MIDI/SYNC DUMP** (F2): slanje jedne sekvence ili svih sekvenci i pjesama drugom RKS-2000XXL-u
    preko MIDI SysEx-a (F5 DO IT); primljeni dump se odmah učitava. **Shift early** (MIDI clock ulaz)
    pomiče reprodukciju za zadane milisekunde unaprijed.
  - **SAVE .ALL**: sve sekvence, pjesme i postavke sekvencera u jednoj datoteci.
- **v1.1:**
  - **MIDI događaji na trackovima**: pitch bend, kontroleri (CC), program change, channel i poly pressure
    s MIDI ulaza snimaju se na trenutni track (REC / OVERDUB) i sviraju na MIDI OUT tracka. Vide se i
    uređuju u STEP EDIT-u (View: ALL EVENTS), brišu u ERASE prozoru po vrsti (Type:), kopiraju s EDIT
    funkcijama i spremaju u projekt i .MID.
  - **Datoteka → Alati za zvuk (Ctrl+T)**: resample (bilo koja frekvencija, 8–16 bita, LOW/MED/HIGH),
    bit-reduce (1–16 bita, smanjenje frekvencije bez filtra, dither, udio obrade), time-stretch
    25–400 %, pitch shift ±24 polutona uz istu duljinu, promjena brzine. Preslušaj, pa spremi kao novi
    zvuk ili zamijeni original.
  - **Datoteka → Vintage zvuk**: glasovi čitaju uzorke kao 16-bitne vrijednosti s linearnom
    interpolacijom, a izlaz se reže na 16 bita bez dithera i ograničava kao 16-bitni pretvarač.
    (Približno ponašanje hardvera, nije mjereno na pravom uređaju.)
  - **Prikaz**: cijeli zaslon (F12), mali / srednji / veliki prozor, prozor na sredinu. Prozor se i dalje
    može povlačiti mišem (proporcije ostaju), a veličina i položaj pamte se do sljedećeg pokretanja.
- **v0.3:** izbornik Datoteka, projekti (.rksp), ASIO, MIDI postavke, SAMPLE ekran (sampling s ulaza
  ili sa zvuka PC-a, KEEP or RETRY), prozor za imena, hrvatski raspored tipkovnice i slova Č Ć Ž Đ Š na LCD-u.
- **PROGRAM (SHIFT + 6, v0.4):** odabir DRUM 1–4, zatim stranice na F tipkama:
  - ASSIGN: pad → nota, nota → zvuk, Pad assign PROGRAM/MASTER, Mode NORMAL / SIMULT (do 3 zvuka) /
    VEL SW / DCY SW (promjena zvuka po jačini udarca ili decayu).
  - PARAMS: Tune, Attack, Decay, Dcy md, Freq, Reson, Voice overlap.
  - DRUM: Pad to internal sound, Program Change i MIDI volume RECEIVE/IGNORE.
  - PURGE: brisanje zvukova koje ne koristi nijedan program.
  - AUTO: kromatska dodjela jednog zvuka svim padovima.
  - OPEN WINDOW otvara prozore: Program (ime, program change, DELETE / NEW / COPY), Assignment View,
    Initialize Pad Assign, Copy Note Parameters, Velo>>Env, Velo/Env>>Filter, Velo>>Pitch i Mute Assign.
- **NOTE VARIATION:** klizač mijenja TUNING / DECAY / ATTACK / FILTER dodijeljene note.
  - SHIFT + AFTER otvara prozor za dodjelu: nota, parametar, raspon i MIDI controller.
  - AFTER: klizač djeluje i na sekvencu, a u OVERDUB načinu se snima.
  - Vrijednost se snima s notom i vidi u STEP EDIT polju Tun/Dcy/Atk/Fil (SHIFT + kotač mijenja vrstu).
- **TRIM (SHIFT + 5):** valni oblik zvuka na LCD-u i stranice:
  - TRIM: St/End, View L/R. LOOP: To, Lngth/End, Loop ON/OFF. ZONE: do 16 zona. PARAMS: Level, Tune, Beat, Sample/New tempo.
  - OPEN WINDOW na St/End/To otvara fini prozor s povećanjem vala (ZOOM- / ZOOM+, VARI/FIX).
  - EDIT [F5]: DISCARD, LOOP FROM ST TO END, SECTION, INSERT, DELETE, SILENCE, REVERSE, TIME STRETCH (+ BPM), SLICE SOUND (iz ZONE, s novim programom).
  - PLAY X [F6]: ALL, ZONE, BEFOR ST, BEFOR TO, AFTR END.
  - Prozor Sound (OPEN WINDOW na Snd:): ime, podaci, DELETE, COPY, CONVRT (STEREO TO MONO, MONO TO STEREO, RE-SAMPLE).
  - SHIFT + klizač NOTE VARIATION postavlja odabrano polje St/End/To.
- **16 LEVELS:** prozor Assign 16 levels, u kojem se bira VELOCITY ili NOTE VAR (TUNING od Original key pada, DECAY, ATTACK, FILTER).
- **MIXER (SHIFT + 7, v0.5):** odabir DRUM 1–4, zatim stranice na F tipkama:
  - STEREO: 16 kanala banke kao trake (Level) i Pan. INDIV: individualni izlaz (1–8 mono ili par 1/2 … 7/8) i razina.
    FXsend: put prema efektu (M1, M2, R1, R2) i razina slanja.
  - Kanal se bira kursorom ili padom; SHIFT + padovi biraju više kanala, ALL CH [F6] mijenja svih 16.
    OPEN WINDOW = Channel Settings (sve postavke note).
  - SETUP: Stereo mix source i Indiv/fx source (PROGRAM / DRUM), Copy pgm mix to drum, Record mix changes,
    FX drum i Master level.
  - FXedit: efekti programa: MULTI FX1/2 (DIST, 4-band FILT, MOD, ECHO, REV) i REVERB 1/2.
    Modul se uključuje s F6, a OPEN WINDOW otvara njegove parametre (SOLO, BYPASS, COPY, MIXER).
    Effect Mixer ima Direct sig, Patch (MOD/ECHO>REV, REV>MOD/ECHO, MOD/ECHO+REV), razine/pan/širinu i izlaz.
  - Modulacija: PHASE SHIFT, FLANGE, CHORUS, ROTARY SPKR (brzina preko MIDI controllera), FMOD/AUTOPAN,
    PITCH SHIFT, PITCH+FB. Jeka: MONO L, MONO L+R, X-OVER, STEREO. Reverb: hale, sobe, GATED 1/2, REVERSE.
  - Individualni izlazi rade s audio karticom s više izlaza (Audio postavke: izlazi 3–10 = MIX OUT 1–8).

- **LOAD (SHIFT + 3) i SAVE (SHIFT + ENTER), v0.6:** datoteke u formatima MPC2000XL-a, pa se zvukovi,
  programi i sekvence mogu prenositi s pravog uređaja (disketa, ZIP, CF kartica) i natrag.
  - „Disk“ je mapa na PC-u (po defaultu `Dokumenti\RKS-2000XXL\DISK`); mijenja se tipkom DISK [F1] na
    LOAD ekranu ili u izborniku Datoteka → *MPC disk (mapa za LOAD / SAVE)…*.
  - LOAD: View bira vrstu datoteka, File datoteku (kotačić); OPEN WINDOW ulazi u mapu, PLAY [F4] sluša zvuk,
    DO IT [F6] otvara prozor za učitavanje:
    `.SND` (zvuk, dodjela na notu), `.PGM` (program + njegovi .SND iz iste mape, u novi ili postojeći program),
    `.APS` (svi programi, pad assign, postavke DRUM 1–4 i mixera), `.MID` (sekvenca s varijacijama nota i
    postavkama trackova), `.ALL` (sve sekvence), `.WAV`.
  - SAVE: SEQ (`.MID`), ALL PROGRAMS (`.APS` + svi `.SND`), PROGRAM (`.PGM` + njegovi `.SND`), SOUND (`.SND`
    ili `.WAV`). Ime se uređuje kao na originalu (16 znakova); postojeća datoteka traži REPLACE.
  - Za sada: `.ALL` se samo učitava; postavke efekata ne pišu se u .PGM/.APS (čuvaju se u projektu `.rksp`).
- **SONG (SHIFT + 1), v0.7:** 20 pjesama, svaka do 250 koraka (sekvenca + broj ponavljanja, Reps 1–99).
  - Srednji red tablice je odabrani korak; kotačić na Step bira korak, na Sequence sekvencu, na Reps ponavljanja.
    INSERT [F6] umeće korak ispred odabranog, DELETE [F5] briše odabrani.
  - PLAY START svira pjesmu od prvog koraka, PLAY od odabranog. Now: pokazuje takt od početka pjesme.
    TEMPO: SEQ (tempo svake sekvence) ili MAS (master tempo). Koraci s praznom sekvencom se preskaču.
  - LOOP: ON + OPEN WINDOW = Loop Song (First step / Last step / Number of steps).
  - OPEN WINDOW na Song: ime pjesme, Default name, DELETE (jedna ili ALL SG) i COPY.
  - CONVRT [F4]: pjesma postaje jedna sekvenca (Track status: REFERENCED TO 1ST SQ, OFF TRACKS IGNORED,
    MERGED ON MIDI CH.).
  - Pjesme se spremaju u projekt i učitavaju iz `.ALL` datoteka (LOAD).
- **MIDI/SYNC (SHIFT + 9), v0.8:**
  - SYNC [F1]: *Sync In* (Mode: OFF / MIDI CLOCK / TIME CODE, Shift early ili Frame rate, Receive MMC) i
    *Sync Out* (Out: A, B ili A/B; Mode: OFF / MIDI CLOCK / TIME CODE, Frame rate, Send MMC).
    - MIDI CLOCK out: Start / Continue + Song Position / Clock / Stop; TIME CODE out: MTC (full frame + quarter frames).
    - MIDI CLOCK in: vanjski Start / Continue / Stop i Song Position upravljaju sekvencerom, tempo daje clock.
      PLAY (ili REC + PLAY) tada samo pripremi snimanje i čeka vanjski Start.
    - TIME CODE in: sekvencer prati MTC (kreće, prati skokove, staje kad MTC prestane). MMC: PLAY, STOP, LOCATE.
  - MIDIsw [F3]: 4 MIDI controllera kao nožni prekidači (PLAY STRT, PLAY, STOP, REC+PLAY, ODUB+PLAY,
    REC/PUNCH, ODUB/PNCH, TAP, PAD BNK A–D, PAD 1–16, F1–F6).
  - MAIN, OPEN WINDOW na `S:` = **MIDI Input**: Receive ch (ALL / 1–16), Prog change > Seq (program change
    bira sekvencu), Sustain pedal to Duration, MIDI filter (Type + Pass?), MONITR (aktivnost kanala).
  - MAIN, OPEN WINDOW na MIDI kanalu = **MIDI Output**: Soft thru (OFF, AS TRACK, OMNI-A/B/AB),
    Device name (ime uređaja za 1A–16B, prikazuje se na MAIN ekranu), MONITR, PANIC (all notes off).

- **TRIM / LOOP / ZONE (v0.8.1):** St/End/Zone red je odmah ispod imena zvuka, val ispod njega, kao na
  originalu. ZONE: zvuk je po defaultu podijeljen na 16 jednakih zona (kao na originalu); OPEN WINDOW na `Zone:` =
  Number of zones (1–16) i DO IT ga dijeli ponovo;
  granice zona se vide kao točkaste crte, `Zone:` bira zonu, St/End je pomiču, PLAY X = ZONE je svira.

- **MISC (SHIFT + 2), v0.9:**
  - PUNCH [F1]: Auto punch (PUNCH IN ONLY / PUNCH OUT ONLY / PUNCH IN OUT) s vremenima IN i OUT
    (takt.doba.tick); TurnON [F6]. Dok je uključen, REC / OVERDUB snimaju samo unutar raspona, a MAIN
    ekran piše „Auto punch function is active!!“ (OFF [F6] ga gasi).
  - TRANS [F2]: transpozicija MIDI trackova (Tr: 00 = svi, ±12 polutonova) u stvarnom vremenu na MIDI OUT;
    drum trackovi ostaju. FIX [F6] trajno mijenja note u odabranim taktovima (Bar).
  - 2ndSEQ [F3]: druga sekvenca svira istovremeno s aktivnom sekvencom ili pjesmom (vrti se u krug
    po svojoj duljini); TurnON / OFF [F6]; MAIN ekran pokazuje „2nd“.
- **OTHER (SHIFT + 8), v0.9:** OTHERS [F1]: Tap averaging (2–4 udarca za TAP TEMPO) i Contrast LCD-a (0–20);
  INIT [F2]: DO IT vraća sve postavke na tvorničke (zvukovi, programi i sekvence ostaju); VER. [F3]: verzija.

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
- ASIO: *ASIO Technology by Steinberg Media Technologies GmbH* (ASIO SDK pod GPLv3; preuzima ga GitHub build).
- JUCE: AGPL-3.0 / JUCE licenca.
- Font ploče: Liberation Sans (SIL OFL 1.1, `design/fonts/`).
- LCD font: X11 misc-fixed 6x10 (javno dobro).
