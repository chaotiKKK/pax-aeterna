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

### Release-Status

Dieser Commit ist der Quell- und Versionsstand 1.0.0. Die öffentlichen
Windows-/Android-Pakete für 1.0.0 wurden in diesem Schritt **nicht** neu gebaut
oder veröffentlicht; das vorhandene Paketpaar ist 0.7.6. Der Quellstand setzt
den Projektversionseintrag auf 1.0.0, erzeugt aber keine Behauptung über ein
fertiges 1.0-Downloadpaket.

### Offene Punkte

- Paarige Windows-/Android-1.0-Pakete inklusive Crossplay-, Cook- und
  Performance-Abnahme fehlen noch.
- Die Balance-Matrix ist stark um 50 % zentriert; die statistisch sichtbare
  Rassendifferenz ist derzeit auf das Schirm-Spiegelduell begrenzt.
- Physische ARM64-/WLAN- und Zwei-Controller-Abnahme bleiben offen.
