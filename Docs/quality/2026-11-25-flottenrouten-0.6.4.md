# Flottenrouten und Speicherprüfung für 0.6.4

## Bedienung

- Ausgewählte Schiffe lassen sich einer nummerierten Flotte zuweisen. Im Flottenkommando führt **Gruppe belegen** in einen Zuweisungsmodus für die Ziffernleiste, der auch per Touch bedienbar ist. Ein gewöhnlicher Tipp ruft die Gruppe ab.
- Eine vollständige Flotte kann zwei bis acht Wegpunkte zwischen Systemen erhalten. Der nächste Sprung beginnt nach Ankunft aller Mitglieder. Feindkontakt oder ein zu niedriger Tankstand hält die Route an. Der Planer zeigt den Grund sowie Fortsetzen und Abbrechen.
- Ein gültiger manueller Bewegungsbefehl ersetzt die restliche Route. Ein bereits gestarteter Sprung bleibt erhalten. Neue Kampagnen verwenden Format 8 für gespeicherte Routen.

[Ansicht bei 1280 × 720](<F:/PaxAeterna/Saved/QualityUpgrade/fleet-routes-20261125/fleet-compact-final.png>) · [Ansicht bei 1920 × 1080](<F:/PaxAeterna/Saved/QualityUpgrade/fleet-routes-20261125/fleet-desktop-final.png>)

## Simulation und Windows

- Die portable Suite meldete 14 bestandene Tests. Sie prüfte gestaffelte Ankunft, zwei unabhängige Flotten, den atomaren Tankstopp, den Gefechtskontakt bei der ersten Ankunft sowie das Fortsetzen, Abbrechen und Laden von Routen. [Portabler Testbericht](<F:/PaxAeterna/Saved/QualityUpgrade/fleet-routing-20261125/portable-final-v1.log>)
- Die native Unreal-Suite meldete 206 bestandene Tests, davon drei mit Warnungen. Die Routenbedienung, Touch-Zuweisung und Befehlsübertragung bestanden ohne Warnung. Der korrigierte öffentliche Build bestand außerdem fünf gezielte Kampagnen- und Speichertests. [Unreal-Testbericht](<F:/PaxAeterna/Saved/QualityUpgrade/fleet-routes-20261125/native-final/index.json>) · [Öffentliche Speichertests](<F:/PaxPublicBuilds/build-output-0.6.4/public-session-suite/index.json>)
- Der native Windows-LAN-Test legte eine Route mit zwei Etappen an. Host und Gast meldeten nach dem Laden mitten im Sprung denselben Zustands-Hash und eine neue Spielstandgeneration. Der Host wies den alten Abbruchbefehl ab. Beide Schiffe erreichten nach der zweiten Etappe gemeinsam das Heimatsystem. [LAN-Protokoll](<F:/PaxAeterna/Saved/QualityUpgrade/fleet-routes-20261125/lan-profile8-runner.log>)
- Das Windows-Shipping-ZIP enthält den Launcher und das gepackte Programm. Der CRC-Test prüfte alle 28 Archiveinträge. [ZIP-Prüfung](<F:/PaxPublicBuilds/build-output-0.6.4/WindowsArchiveVerification.json>)

## Android-Speicherfehler aus 0.6.3

Beim Tippen auf „Hier speichern“ legte die veröffentlichte Android-App eine temporäre Slotdatei an und schloss sie nach dem Schreiben. Der anschließende native Dateiaufruf verwendete den virtuellen Unreal-Pfad. Die App löschte die temporäre Datei, während der Slot leer blieb. Die korrigierte Version verwendet die physische Android-Plattformdatei. Sie löst beide Pfade in der App-Sandbox auf und benennt die Datei danach atomar um. [Dateiereignisse in 0.6.3](<F:/PaxPublicBuilds/build-output-0.6.4/android-upgrade-baseline/save-file-events.log>) · [Korrektur](<F:/PaxAeterna/Source/PaxGame/Private/PaxCampaignSaves.cpp:24>)
