# Fraktions-Trümmer für die lokale Beta 0.7.4

## Umgesetzter Stand

Sechs vorhandene, erfolgreich texturierte Meshy-Smart-Topology-Modelle ergänzen
die drei bereits vorhandenen Fraktionsfragmente. Die vorhandene gemeinsame
Darstellung lädt jetzt drei Formen je Fraktion: Panzerplatte und Reaktorgehäuse
für Terraner, Carapax und Biostrebe für Organische, Prisma und Gitterbruchstück
für Kristalline. Kampagne, Titel und Survival verwenden denselben Trümmerpool.
Es wurden keine neuen kostenpflichtigen Meshy-Aufträge eingereicht.

Die sechs zusätzlichen Meshes besitzen jeweils 3000/1200/360 Dreiecke,
eine Materialsektion und 512-Pixel-PBR-Texturen. Die unveränderten 4K-GLBs
liegen unter `Assets/Generated/Meshy/20261128-faction-debris-smarttopology-r1/textured-glb`.
Die geprüften Blender- und Unreal-Receipts liegen unter
`Assets/Generated/Meshy/20261128-faction-debris/prepared-*`.

`prepare_meshy_system_asset.py` unterstützt ein ausdrückliches
`--texture-max-size`: Farb- und Materialmaps werden verkleinert, Normalenvektoren
nach der Verkleinerung normiert. Ohne diesen Parameter bleibt das bisherige
Texturlimit wirksam. Fragmente werden pro LOD anhand der tatsächlich referenzierten
Geometrie zentriert; lose Vertices nach der Reduktion werden entfernt.

## Prüfungen und ihre Grenzen

- Editor-Build nach dem neuen Asset-Test erfolgreich.
- Der neue Pin `Pax.Combat.Visual.FactionDebrisAssets` war vor dem Import rot:
  nur drei statt neun Varianten geladen. Nach dem Import grün.
- Der gezielte Lauf `Pax.Combat.Visual + Pax.Campaign.Feedback.Visual` bestand
  neun Prüfungen ohne Warnungen, Fehler oder übersprungene Tests.
- Alle 30 neuen Unreal-Paketdateien wurden gegen die sechs Import-Receipts gehasht.
- Der finale native Gefechts-Capture enthält acht Bilder und einen Abschuss,
  `valid=true`, `combatValid=true`, Format 15. Der Capture und sein PowerShell-Prüfer
  erwarteten vorher noch Format 12. Beide verlangen nun explizit das neue
  Fog-of-War-Profil statt einer geöffneten Versionsspanne.
- Der Effektpool behält 24 Slots auf Desktop und 12 auf mobilen Plattformen.
  Die Tests prüfen Animation, Ablauf, Wiederverwendung und Begrenzung mit den
  tatsächlichen importierten Meshes.
- Die Bilder zeigen weiterhin eine zu dominante Schockwelle. Die Aufnahme ist
  ein technischer Funktionsnachweis; die Explosion hat noch keine visuelle
  Endabnahme für das gewünschte Spielgefühl.

## Nachweise

- `D:/PaxAeterna-Work/Debris-20261128-r2/native-red/index.json`
- `D:/PaxAeterna-Work/Debris-20261128-r4/native-green/index.json`
- `D:/PaxAeterna-Work/Debris-20261128-r4/native-import-verification.json`
- `D:/PaxAeterna-Work/Debris-20261128-r4/battle-capture-final.json`
- `D:/PaxAeterna-Work/Debris-20261128-r4/capture-final-runner.log`
- `Assets/Generated/Meshy/20261128-faction-debris-smarttopology-r1/verified-texture-tasks.json`

## Lokales Windows-Paket und Messung

Der Windows-Development-Build wurde erfolgreich gekocht, gestaged und nach
`D:/PaxAeterna-Beta-0.7.4-Beta2/Windows` archiviert. Die echte IoStore-Inventarliste
enthält exakt die 30 zusätzlich importierten Paketdateien.

Der historische Benchmark `Pax.Campaign.PhysicalHome.v1` brach zuerst ab, weil
der neue Fog-of-War-Standard das feste Format-4-Testprofil auf Format 15 anhob.
Nur die versionierten Benchmark-Fixtures setzen jetzt `GalaxyFogOfWarVersion=0`
explizit. Neue Spiele behalten den Standard 1. Die Format- und Ergebnisprüfungen
des Benchmarks wurden beibehalten.

Nach dieser Korrektur wurde das Development-Spieltarget erfolgreich neu gelinkt
und nur seine EXE in der eigenen lokalen Beta ersetzt. Der vorherige Kandidat
wurde außerhalb des Pakets gesichert; die gekochten Inhalte blieben unverändert.
`beta2-binary-refresh.json` dokumentiert beide EXE-Hashes und den Buildlog.

Die aktualisierte Paket-EXE bestand den Benchmark mit `valid=true`: 29,999 Sekunden,
7217 Samples, 240,58 FPS Mittel, 4,896 ms Frame-P95 und 4,422 ms GPU-P95.
1920×1080, Epic, RTX 5070 Laptop GPU, VSync aus, 100 Prozent Auflösung.
Das ist die unveränderte physikalische System-Testszene mit vier Schiffen und
sechs Heimatplaneten; sie misst weder ein großes Gefecht noch die Monitor-Ausgabezeit.

Zusätzliche Nachweise unter `D:/PaxAeterna-Work/Debris-20261128-r4/`:

- `windows-beta2-package.log`
- `beta2-container-verification.json`
- `benchmark-profile-game-build.log`
- `beta2-binary-refresh.json`
- `beta2-system-benchmark-green/run-1.json`

Ein Android-Paket, Crossplay dieses Kandidaten und ein öffentlicher Release sind
noch nicht belegt. Die lokalen Blender-Ausgaben und Fehlversuche wurden erhalten.
