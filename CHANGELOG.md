# Changelog

## [1.0.1] – 2026-12-01

### Gefechtstiefe und Bericht

- Kompakte Bereitschaftsanzeige im Gefechts-HUD: Moral, Crew, Munition,
  Schildausfall und Schildadaption des ausgewählten Verbands auf einen Blick.
- Gefechtsbericht mit vier Seiten: Übersicht, Teilnehmer, Analyse und Verlauf.
- Reproduzierbares Gefechtsurteil (0–100, Note A–D) aus Sieg, Überlebenden,
  Trefferquote, Schadensanteil, Moral, Munition und Schildadaption.
- Automatische Nachbesprechung mit priorisierten, umsetzbaren Hinweisen statt
  einer reinen Textwand.
- Waffenwirkung aus dem tatsächlichen Schussjournal: Schüsse, Treffer,
  abgefangene Salven sowie gedeckter Schild- und Hüllenschaden je Modul.
- Veteranenakte je überlebendem Schiff aus den vorhandenen abgeschlossenen
  Berichten: Einsätze, Siege, Überlebensrate, Abschüsse und Schadensbilanz.
- Gefechtsverlauf als Vier-Sekunden-Schadenspuls mit Treffer- und
  Schadenssummen; ältere, nicht mehr im Journal vorhandene Pulse werden nicht
  geschätzt.
- Schnellaktionen vom Bericht direkt zu Flotte und Werft; der Bericht bleibt
  schreibgeschützt und verändert keinen Kampagnenzustand.

### Kompatibilität

- Keine neue Save-Formatversion: alle Auswertungen lesen bestehende
  Telemetrie, Berichte und das vorhandene Schussjournal.
- Bestehende Spielstände und Profile bleiben unverändert lesbar.

### Qualität

- Editor-Build: erfolgreich.
- Fokussierte Berichtsrouting- und Bereitschaftstests: erfolgreich.
- Vollständige Unreal-Automation-Suite: **397 succeeded, 0 failed, 0 not run**.
- Python-Werkzeuge: **265 Tests OK**, CI-Werkzeuge: **12 Tests OK**.

### Release-Artefakte 1.0.1

- Windows-ZIP `PaxAeterna-1.0.1-Windows.zip`: 681.475.037 Bytes,
  SHA-256 `90c7142a26c65ef5d8c944784e376b451380d0ec9ebdf01780bce9606e028333`.
  39 Mitglieder, vollständige CRC-/Größen-/SHA-256-Prüfung aus dem
  Shipping-Layout, inklusive GameInput-Redistributable und Credits.
- Public Build Inputs: SHA-256
  `48a587de434b0946a8ab81eaaee746dcb80a6c4118953726519caeacabe4f3fc`
  (1.430 Dateien, Profil `cruisers-and-raid-smart-factory-v1`).
- Windows-Patchrelease. Die Android-SDK-Umgebung ist auf diesem Host weiterhin
  ungültig; für 1.0.1 wird daher kein Android-Paket behauptet.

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
