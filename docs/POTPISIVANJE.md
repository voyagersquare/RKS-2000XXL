# Potpisivanje programa (code signing)

Bez potpisa Windows pri pokretanju instalacije prikazuje upozorenje "Nepoznati izdavač"
(i često plavi SmartScreen prozor "Windows je zaštitio vaše računalo").
Potpis dokazuje tko je izdao program i da nije mijenjan nakon potpisivanja.

## Što treba kupiti

Certifikat za potpisivanje koda (**OV code signing**, na ime osobe ili tvrtke) kod izdavača
certifikata. Od lipnja 2023. ključ takvog certifikata mora biti na hardverskom tokenu ili u
"oblaku" izdavača, pa se obična `.pfx` datoteka više ne može koristiti u GitHub Actions.

GitHub workflow ovog projekta je pripremljen za **SSL.com eSigner** (potpisivanje u oblaku):

1. Kupite **OV Code Signing** certifikat na ssl.com (za osobu: *Individual Validation*, za
   tvrtku: *Organization Validation*) i prođite provjeru identiteta (osobna iskaznica / podaci tvrtke).
2. Uključite certifikat u **eSigner** (u SSL.com korisničkom računu) i postavite
   automatsko potpisivanje (TOTP tajna - "QR code / secret code" pri postavljanju eSignera).
3. Na GitHubu: repozitorij → **Settings → Secrets and variables → Actions → New repository secret**
   i dodajte četiri tajne:
   - `ES_USERNAME` - korisničko ime na SSL.com
   - `ES_PASSWORD` - lozinka na SSL.com
   - `CREDENTIAL_ID` - ID certifikata u eSigneru
   - `ES_TOTP_SECRET` - TOTP tajna za automatsko potpisivanje
4. Sljedeći build sam potpisuje `RKS-2000XXL.exe` i instalacijski program. Dok tajne nisu
   upisane, build radi kao i do sada, samo bez potpisa.

Napomene:
- **Microsoft Artifact Signing** (bivši Trusted Signing) je jeftiniji, ali je za pojedince
  dostupan samo u SAD-u i Kanadi; tvrtke iz EU ga mogu koristiti. Workflow bi se tada morao
  prebaciti na Microsoftovu GitHub akciju.
- I s potpisom SmartScreen može prvih tjedana pokazivati upozorenje dok program ne stekne
  "ugled" (dovoljan broj preuzimanja). Natpis "Nepoznati izdavač" nestaje odmah - umjesto njega
  piše ime s certifikata.
- Program za uklanjanje (unins000.exe) za sada ostaje nepotpisan.
