# Hologramm-Ansichten für Pax Aeterna

Die Galaxiekarte zeigt das Sternenband, bewohnte Systeme, eigene Schiffe und den Sprunggraphen. In der Systemansicht bilden das Raster, der Zentralstern und die Höhenlinien eine gemeinsame Bühne. Planetenkörper, Anlagen und Schiffe verankern ihre Beschriftungen am jeweiligen 3D-Objekt. Die maßstäbliche Darstellung bleibt als auswählbare Ansicht verfügbar.

- [x] Sternenband importieren. Galaxiekarte mit gut lesbaren Sternen, Sprungrouten und eigenen Kontakten prüfen.
- [x] Taktische Systemprojektion für größere Planeten und klar erkennbare Schiffe abstimmen. Beschriftungen um planetare Anlagen, Orbitalstationen und Systembauten erweitern. Nur tatsächlich gebaute Anlagen und sichtbare Schiffe anzeigen.
- [x] Kamerawahl, Planetensprung und Anzeige kompakt und bedienbar anordnen. Ausgewählte und ungruppierte Schiffe sowie der Sprung zwischen Systemen bleiben per Maus bedienbar.
- [x] Unreal-Tests und frische Aufnahmen von Galaxie, taktischem System, maßstäblichem System und Planetenfokus prüfen. Für die Aufnahmen mit Werft und Systembauten eine Testpartie über reguläre Befehle ausbauen.

## Abnahme 0.6.1

Der Win64-Shipping-Build und 186 Tests sind bestanden. Der Unreal-Lauf enthält zwei Warnungen in der Flotten-Hotkey-Prüfung und beim absichtlich ungültigen Testgebäude.

Aus demselben gepackten Build stammen die geprüften Ansichten von Galaxie, taktischem System, maßstäblichem System, Planetenfokus und dem HUD bei 1280 × 720. Die entwickelte Testpartie verwendet reguläre Bau- und Forschungsbefehle. Der Renderer weist drei Instanzen von Oberflächenanlagen, eine planetare Orbitalwerft und eine Systemanlage nach. Taktische und maßstäbliche Darstellung verwenden denselben Spielstand-Hash. Bei 720p liegen einzelne Beschriftungen dicht an den Sprungmarkern.

Die 36 Dateien von `F:/PaxAeterna/Releases/PaxAeterna_0_6_1_Hologramm_Windows_Test.zip` wurden anhand ihrer SHA-256-Summen geprüft. Die ausgelieferte `PaxAeterna.exe` startete auf der Standardkarte und erreichte nach dem Studiologo das Hauptmenü. Die Nachweise liegen unter `F:/PaxAeterna/Saved/QualityUpgrade/hologram-20261124`. Windows meldete ein aktives Display. Die grafischen Prüfungen liefen ohne sichtbares Spielfenster.
