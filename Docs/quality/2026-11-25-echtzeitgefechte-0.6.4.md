# Echtzeitgefechte und Direktflug in Pax Aeterna 0.6.4

## Steuerung

- Linksklick wählt ein eigenes Schiff. Ein gezogener Auswahlrahmen oder die Gruppen 1–9 wählen mehrere Schiffe. Rechtsklick auf freien Raum erteilt einen Bewegungskurs, Rechtsklick auf einen Gegner einen Angriffsbefehl.
- Auf Android wählt ein Tipp das Schiff. Langes Drücken auf das Ziel erteilt den Befehl.
- Direkte Systemverbindungen und die Sprungweite bestimmen erreichbare Ziele. Schiffe können diese Strecken beliebig oft bereisen. Beim Laden eines älteren Spielstands bleiben aktive Flüge erhalten. Vorgemerkte Folgeetappen entfallen.
- Im Flottengefecht hält die Taktik „Halten“ die momentane Position. Ein Angriffsbefehl löst den Haltepunkt. Ein eigener Rückzugsbefehl bindet das Schiff bis zur Flucht.
- Bombardements haben pro Schiff eine eigene Ladezeit. Die planetare Abwehr feuert im Orbit zurück. Eine Landung dauert fünf simulierte Sekunden und kann durch einen neuen Kurs oder einen Flottenkontakt unterbrochen werden.

## Verifikation

Die portable Suite unter `Saved/QualityUpgrade/realtime-combat-20261125/portable-test-final.log` enthält 16 bestandene Testziele. Die Gefechtsfälle decken den Wechsel vom Bewegungskurs zum Angriff, getrennte Bombardements, Abwehrfeuer, Abbruch und Speichern einer laufenden Landung ab. Die Flugtests prüfen wiederholte Sprünge mit einem gespeicherten Treibstoffwert von null und das Laden einer alten Kampagne während eines Sprungs.

Zwei vollständige Durchläufe des Seed-42-Szenarios mit KI und 29 Befehlen endeten im neuen Profil bei Tick 3299 mit demselben Siegstand. Der Durchlauf deckt Orbitverteidigung, ein manuelles Manöver im laufenden Raumgefecht und zwei Landungen über je 20 Ticks ab. Beide laufenden Landungen und der Siegstand überstanden Speichern und Laden. Der Beleg liegt unter `E:/PaxPublicBuildCache/pax-profile9-replay-20261125/proof.json`.

Der Unreal-Editor-Build aus dem Projekt wird unter `Saved/QualityUpgrade/realtime-combat-20261125/EditorBuildFinal.log` protokolliert. Für die Veröffentlichung gilt das Format-9-Profil mit den Quittungen des tatsächlich gepaarten Windows- und Android-Builds.

Der native Durchlauf für die Gefechtsdarstellung enthält 206 bestandene Tests und drei Warnungen. `Saved/QualityUpgrade/realtime-combat-20261125/native-battle-stage/index.json` enthält auch die Tests für die neue Kampagne aller drei Rassen, die Flottenverwaltung und die Landung über die Planetenansicht.

Der lokale LAN-Lauf unter `Saved/QualityUpgrade/realtime-combat-20261125/lan-format9` ließ den Client zwei Schiffe ohne Treibstoff bewegen. Nach dem Laden mitten im Flug bestätigten beide Teilnehmer dieselbe Kampagnengeneration und denselben Zustand. Anschließend bestätigten beide die Ankunft im Zielsystem.

Die Offscreen-Aufnahmen im selben Nachweisordner umfassen Galaxie, System, Planet und Flotte sowie das Echtzeitgefecht mit ausgeblendeter Galaxiekarte und ausgewähltem Schiff. Der Gefechtsbericht bestätigt die anschließende Rückkehr der strategischen Karte.

## Paketabnahme

Windows und Android wurden aus demselben geprüften öffentlichen Assetprofil gebaut. Die Archivprüfung deckte 28 ZIP-Einträge und 556 APK-Einträge sowie die Konfigurationen beider Pakete ab. Die Windows-Gefechtsaufnahme und der Crossplay-Lauf verwendeten das aus dem finalen ZIP entpackte Shipping-Programm. [Archivbeleg](F:/PaxPublicBuilds/build-output-0.6.4-combat/ArchiveAndConfigVerification.json) · [Gefechtsaufnahme](F:/PaxPublicBuilds/build-output-0.6.4-combat/windows-release-battle.png)

Das Windows-Programm und die signierte APK auf Android API 36 bestätigten nach dem Laden mitten im Flug bei Tick 7 denselben Zustand und bei Tick 41 die Ankunft beider Schiffe. Die Android-App schrieb eine Sicherung beim Überschreiben, lud den neuen Slot und speicherte einen aus Format 6 geladenen Spielstand als Format 9. Der ursprüngliche Slot blieb bytegleich. [Crossplay-Beleg](F:/PaxPublicBuilds/build-output-0.6.4-combat/crossplay-windows-android/crossplay.json) · [Android-Speicherbeleg](F:/PaxPublicBuilds/build-output-0.6.4-combat/AndroidSaveVerification.json)

Die Planeten-Nahansicht erreichte im Windows-Shipping-Build bei 1920 × 1080 über 30 Sekunden und 7556 Frames ein 95. Perzentil von 4,36 ms pro Frame. Der Test lief offscreen. Android lief im Emulator mit SwiftShader. Dort erschienen Materialien übersättigt und die Speicherliste zeigte einen Datumsplatzhalter. Die Prüfung per echtem Android-Gerät und gemeinsamem WLAN steht aus. [Messdaten](F:/PaxPublicBuilds/build-output-0.6.4-combat/planet-close-shipping/run-1.json)

Windows-ZIP, APK und Prüfsummen sind öffentlich. Die SHA-256-Werte und Dateigrößen aller drei GitHub-Downloads stimmen mit den geprüften lokalen Dateien überein. [GitHub-Release 0.6.4](https://github.com/chaotiKKK/pax-aeterna/releases/tag/v0.6.4) · [Veröffentlichungsbeleg](F:/PaxPublicBuilds/build-output-0.6.4-combat/GitHubReleaseVerification.json)
