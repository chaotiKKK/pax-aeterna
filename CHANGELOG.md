# Changelog

## [1.0.0] – 2026-11-30

### Balance und Taktik

- Rassenbewusster Taktik-Balance-Harness über alle Rassen aus
  `FPaxCampaignCatalog::ExpandedRaces()`.
- 3 Rassen × 3 Gegnerrassen × 16 Doktrinpaarungen × 3 Profile × 200 Seeds.
- 86.400 Kämpfe pro Lauf, reproduzierbare Seed-Ableitung, Same-Seed-Determinismus.
- Wilson-95-%-CIs, Doktrinbänder und Rassen-/Profil-Achse in JSON und CSV.
- Guardrail `Tools/ci/run_tactic_balance.ps1` mit Exit-Code 0.
- Frontier-Verteidigung: Räuberhülle auf 75 % reduziert, damit die bestehende
  Gate-Defence-Pipeline innerhalb des Frontier-Fensters auflöst.

### Qualität

- Volle Unreal-Automation-Suite: **370 succeeded, 0 failed, 0 skipped**.
- Harness-Lauf: **pass=yes**, **deterministic=yes**, 0 Draws, 55 Sekunden.
- Capture `Saved/Captures/TacticHold-Balance-20261130.json`: `valid=true`.

### Release-Artefakte 1.0.0

- Windows-ZIP `PaxAeterna-1.0.0-Windows.zip`: 613.597.442 Bytes,
  SHA-256 `6dbb2d1f867166ff437ef9716e5670eb7fb77fecd3d79887cfa10d1c5ea944ab`.
  Das ZIP wurde mit vollständiger Mitglieder-/CRC-Prüfung aus dem
  Shipping-Layout erzeugt.
- Android-APK `PaxAeterna-1.0.0-Android.apk`: 397.931.452 Bytes,
  SHA-256 `5abb59d0ef1aa53440d89b7e28143c4f89f7c3f9dcd1208a898a645d01141c2b`.
  Version 1.0.0, VersionCode 1000000, Universal-ABI arm64-v8a + x86_64,
  v2/v3-signiert mit dem bestehenden Distributionsschlüssel.
- Öffentliche Build-Inputs: SHA-256
  `92219bbffa1840e810cc1256a2e3dcae067fd8063aceb2f86907afba0078b4e8`
  (1.388 Dateien, 97 ausgeschlossene lokale Dateien).
- Quell-Automation: 370 succeeded, 0 failed, 0 skipped. Der paketierte
  Stagen-Lauf meldete 355 erfolgreiche Tests und einen UI-Flake
  (`SystemPlanetCalloutOrders`); der isolierte Wiederholungslauf war grün.

### Offene Punkte

- Crossplay-, Cook-Inventar- und Performance-Abnahme wurden für dieses
  Paketpaar nicht erneut vollständig durchgeführt.
- Die Balance-Matrix ist stark um 50 % zentriert; die statistisch sichtbare
  Rassendifferenz ist derzeit auf das Schirm-Spiegelduell begrenzt.
- Physische ARM64-/WLAN- und Zwei-Controller-Abnahme bleiben offen.
