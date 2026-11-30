# Vorschlag: modularer Schiffsentwurf und Flaggschiff als Kommandoschiff

Stand: 16. November 2026. Dieser Vorschlag ergänzt den neuen Spielumfang. Er ist
eine statische Planung: Es wurden dafür keine Generatoren, Spielquellen oder
Assets geändert und keine Blender-/Unreal-Prozesse gestartet. Die Umsetzung und
die gemeinsame Datenstruktur werden mit Session-, Katalog- und UI-Arbeit abgestimmt.

## Ziel und vorhandener Anschluss

Der Designer zeigt den gewählten Rumpf und die tatsächlich zusammengestellte
Ausrüstung als drehbares Schiff. Die Darstellung folgt dem Forschungs- und
Entwurfskatalog. Sie berechnet keine eigenen Freischaltungen, Kosten, Energie-
oder Kampfwerte. Dasselbe visuelle Rezept wird später in der Flottenansicht und
im Gefecht verwendet. Die Galaxie bleibt der Ausgangspunkt; der Designer erhält
einen eigenen Bildschirm mit Rückkehr zur Galaxie und Behandlung ungespeicherter
Änderungen.

Aktuell speichert `FSimDesign` in `Source/PaxSim/FPaxSimTypes.h` eine Entwurfs-ID,
`HullClassId` und geordnete `ModuleIds`. `UPaxDesignerPanel` in
`Source/PaxGame/Private/PaxInfoPanels.cpp` ist bislang auf Korvette, zwei Plätze
und das Hinzufügen von Kinetik beschränkt. Die vorhandenen Blender-Schiffe
enthalten fest angebaute Geschütze. Zusätzliche Module einfach darüberzusetzen
würde die Ausrüstung falsch darstellen; für den modularen Pfad werden deshalb
eigene Rumpfbasen ohne austauschbare Bewaffnung exportiert.

### Stabile IDs und visuelle Zuordnung

| Simulations-ID | Bedeutung | Vorhanden | Vorgeschlagener modularer Anschluss |
|---:|---|---|---|
| 1 | Arche | `ARK_01` | Bestehenden Rumpf erhalten; Ausrüstung nur nach Katalogregeln |
| 2 | Korvette | `CRV_Lance_01` | Neue Basis `CRV_Lance_Hull_01` ohne feste Waffen |
| 3 | Kreuzer | `CRL_Vigil_01` | Neue Basis `CRL_Vigil_Hull_01` ohne feste Waffen |
| 4 | Linienschiff | Kein eigenes Linien-Mesh | Eigene Basis `LNS_Vigil_Hull_01`; nicht still als Korvette darstellen |
| 5 | Flaggschiff / Kommandoschiff | Neu | Neue Basis `FLG_Aegis_01` mit ausgeprägter Kommandozentrale |

Die IDs 1–4 bleiben erhalten, 5 wird angefügt. Die alten AssetLibrary-Indizes
haben eine andere Bedeutung: **0=Korvette, 1=Kreuzer, 2=Arche**. Daher einen
ausdrücklichen Zugang nach `HullClassId` ergänzen, beispielsweise
`LoadShipHullForHullId`, und die bisherigen Aufrufer kompatibel halten.
Katalognamen sind maßgeblich: Der vorhandene Meshname `CRL_Vigil_01` benennt trotz
„Vigil“ den Kreuzer, während der Simulationskatalog „Vigil“ beim Linienschiff führt.
Die Dateinamen werden deshalb nicht als Spielregel oder Klassen-ID interpretiert.

## Datenfluss und Vorschau

Ein Adapter wandelt den bearbeiteten, noch nicht gespeicherten Entwurf in einen
rein visuellen Datensatz um: Rumpf-ID, geordnete Modul-/Slot-IDs, visuelle
Modulfamilie, Ausrüstungsstufe und Fraktionsfarbe. Die vorhandenen Modul-IDs
1 Kinetik, 2 Ionenlanze, 3 Raketenbucht, 4 Schild, 5 Panzerung und 6 Reaktorkern
bleiben lesbar. Neue Forschungsstufen und Kerne kommen aus dem erweiterten
Katalog; ihre endgültigen IDs und Regeln gehören in die Domänenarbeit.

Jedes Rumpfrezept nennt das Basis-Mesh und lokale Anbaupunkte. Vorgeschlagene
Anbauteilfamilien: `MOD_Kinetic_01`, `MOD_Ion_01`, `MOD_Missile_01`,
`MOD_Shield_01`, `MOD_Armour_01`, `MOD_Core_01`, `MOD_CommandArray_01`.
Jeder Punkt hat eine stabile ID, den Raum `HullLocal`, Position in Metern,
Euler-XYZ-Drehung in Grad und positive Skalierung. Der Import konvertiert die
Position genau einmal in Zentimeter; eine spätere Darstellungsskalierung wird
auf die gesamte Baugruppe einschließlich Anbauteilen angewandt.
Eine Kernwahl verändert sichtbar Reaktorgehäuse/Radiator und die Detailanzeige.
Verdeckte Systeme erhalten nachvollziehbare markierte Positionen in der
Designeransicht; daraus wird keine zusätzliche Spielwirkung abgeleitet.

Die Zuordnung bleibt deterministisch: bestehende Slot-IDs/Indizes erhalten ihre
Position; Waffen kommen an kompatible Waffenpunkte, Kerne an Kernpunkte.
Bei mehrfachen gleichen Waffen bleiben deren einzelne Plätze unterscheidbar.
Spiegelpunkte sind eigene Namen mit eigener Ausrichtung, keine negativen
Skalierungen. Waffenmündungen erhalten benannte lokale Punkte für spätere
Effekte. Ungültige oder unbekannte Einträge bleiben als erklärbarer Fehler
sichtbar; sie werden nicht still durch andere Waffen ersetzt.

Der Designer liest Freischaltungen aus dem Session-Zustand und erklärt gesperrte
Auswahlmöglichkeiten. Der Speicherversuch wird erneut von der Domäne geprüft.
Eine Vorschau allein erzeugt kein Schiff, verbraucht keine Ressourcen und verändert
keinen Forschungsstand. Neue und eigene Rassen können die Fraktionspalette und
Bezeichnung liefern; ein eigener Meshsatz pro Rasse wird damit noch nicht behauptet.

### Laufzeitfähige Darstellung

Vorgeschlagene neue Dateien unter `Source/PaxGame`:

- `Public/PaxShipVisualComponent.h` und `Private/PaxShipVisualComponent.cpp`:
  gemeinsamer Aufbau aus Basis und Anbauteilen, Material auf allen Slots,
  Bounds und benannte Mündungspunkte; keine Simulations-Ticks.
- `Public/PaxShipPreviewActor.h` und `Private/PaxShipPreviewActor.cpp`:
  Capture-Kamera, isolierte Bühnenbeleuchtung und RenderTarget für den Designer.
- `Public/PaxShipVisualCatalog.h` und `Private/PaxShipVisualCatalog.cpp`:
  eindeutige Hull-/Modul-ID-Zuordnung und geprüfte Anbaupunktdaten. Ein später
  erzeugtes DataAsset ist möglich; der Simulationskern bleibt ohne Unreal-Abhängigkeit.

Der UI-Bildschirm erhält nur Entwurfsdaten und das Vorschaubild. Für Windows
genügt zunächst ein RenderTarget mit etwa 1024×640 Pixeln. `SceneCapture2D`
zeigt ausschließlich die Vorschau-Komponenten. Bühnenlichter verwenden einen
reservierten Lichtkanal; die Szene verändert weder Galaxiekamera noch globale
Belichtung und macht andere Spielobjekte nicht unsichtbar. Keine nur im Editor
verfügbare `FPreviewScene` als Voraussetzung für den gepackten Build verwenden.

Neu rendern bei Rumpf-/Moduländerung, Drehen, Zoomen oder Größenwechsel; während
einer Bewegung auf höchstens 30 Capture-Aktualisierungen pro Sekunde begrenzen.
Im Leerlauf und bei geschlossenem Designer nicht fortlaufend erfassen.
Vorschauinteraktion bleibt bei angehaltener Spielsimulation möglich; sie
verwendet Eingabe-/Echtzeit und führt die Simulation nicht weiter. Beim Schließen
Capture und Komponenten freigeben. Die existierende `PaxScreenshotLibrary` bleibt
ein Werkzeug für PNG-Nachweise, nicht der interaktive UI-Datenweg.

Für dynamische Gefechte verwendet der Renderer denselben Bauplan. Nah betrachtete
Schiffe dürfen einzelne Komponenten führen; große Formationen gruppieren gleiche
Rumpf-/Modul-Meshes und Fraktionsmaterialien in wiederverwendbaren Instanzgruppen.
Ein Laufzeit-Mesh-Neubau für jede mögliche Ausrüstungskombination ist nicht nötig.
Projektilursprünge stammen aus den passenden Waffenpunkten; Treffer, Schaden,
Abklingzeiten und Kommandowirkung bleiben autoritative Simulationsdaten.

## Flaggschiff: konkrete Gestaltungsrichtung

`FLG_Aegis_01` wird ein **Kommandoschiff** mit breit geschützter Mitte, deutlich
erhöhter Brücke, gestaffelten Sensor-/Kommunikationsflächen und einem klar
erkennbaren dorsalen Kommandomodul. Ein längerer ruhiger Bug, vier rückwärtige
Antriebe und breite seitliche Radiatoren unterscheiden es von der spitzen
Korvette und dem bewaffneten Kreuzer. Keine einzelne übergroße Kanone als
Identitätsmerkmal. Graphitfarbene Technik, elfenbeinfarbene Panzerung und die
gewählte Fraktionsfarbe setzen den bestehenden Stil fort.

Vorgeschlagene Quellgröße etwa 30×13×7 m, Ursprung im gemeinsamen Designraum,
Bug +X, oben +Z. Das ist ein Produktionsmaß für diese Darstellung, keine neu
festgelegte Simulationsgröße. Waffenplätze bleiben von Kommandoaufbau und
Sensorflächen frei. Die aktuelle Forschungs-/Katalogarbeit legt Plätze, Kosten,
Energie und etwaige Führungswirkung fest; Geometrie und Beleuchtung vergeben
keine Boni. Ein Flottenkennzeichen im UI ergänzt die aus großer Entfernung
lesbare Silhouette.

## Produktion, Budgets und Erweiterungspfade

Neue Produktion über `Tools/blender/build_modular_ships.py`, mit den vorhandenen
Helfern `loft`, `engine`, `turret`, `prepare`, `export_asset` und dem gemeinsamen
2k-PBR-Atlas. `build_ships.py` und die geprüften vollständigen Schiffe bleiben
zunächst reproduzierbar. Neue Quellen unter `Tools/blender/source`, FBX unter
`Tools/blender/out`, Anbaupunkte im versionierten Assetmanifest.
Der Exporthelfer erhält eine ausdrückliche Kategorie und Generatorherkunft:
Ein einzelner Kern darf vollständig akzentiert sein, ein reiner Rumpf vollständig
unmarkiert. Die bisherige Prüfung auf beide R-Werte gilt für vollständige Schiffe;
das Gesamtbudget und die korrekte Maske werden zusätzlich an der Baugruppe geprüft.
Jedes Modul und jeder Rumpf erhält drei explizite LODs mit gleichbleibenden
lokalen Anbaupunkten. Die aktuellen Exportregeln schließen Blender-Empties aus;
Socket-Empties würden ohne Importerweiterung verloren gehen. Deshalb benannte
Anbaupunkte ausdrücklich als geprüfte Daten übernehmen und beim Import in den
Laufzeitkatalog übertragen.

| Budget für die vollständige Flaggschiff-Konfiguration | LOD0 | LOD1 | LOD2 |
|---|---:|---:|---:|
| Basisrumpf | ≤52.000 | ≤16.000 | ≤2.800 |
| Bis zu acht sichtbare Waffen, je | ≤1.400 | ≤450 | ≤140 |
| Sichtbarer Kern | ≤1.800 | ≤450 | ≤180 |
| Kommandoaufbau | ≤3.500 | ≤800 | ≤400 |
| Bis zu zwei Zusatzmodule, je | ≤700 | ≤350 | ≤120 |
| Gesamt bei dieser Referenzbelegung | ≤69.900 | ≤21.550 | ≤4.740 |

Das sind **vorgeschlagene Obergrenzen**, keine erzeugten oder gemessenen Werte.
Die Referenzbelegung ist ein visueller Belastungsfall, keine Festlegung der
Spielbalance. Bei anderen Slotzahlen wird das Gesamtbudget neu geprüft; 5.000
Dreiecke für das vollständige Schiffs-LOD2 bleiben die Grenze. Materialslots je
Teil höchstens zwei; gemeinsame Materialien und begrenzte Instanzgruppen halten
Draw Calls kontrollierbar. Die vorhandenen 2k-Texturen reichen für den ersten Satz.

`Tools/unreal/Import/import_assets.py` und `import_contract.py` erhalten neue
Gruppen für `/Game/Pax/Ships/Hulls` und `/Game/Pax/Ships/Modules`. Sie müssen das
zusammengesetzte Budget und die Anbaupunkt-Kompatibilität zusätzlich zu den
bisherigen Einzelmesh-Prüfungen prüfen. Das bestehende unveränderliche
Texturimport-/Staging-/Backupverfahren bleibt maßgeblich. Neue Pflichtassets
werden erst nach erfolgreicher Erzeugung in den verbindlichen Import aufgenommen;
ein vorläufiger Designer kann fehlende Darstellungen kennzeichnen, aber damit
keine vollständige visuelle Abnahme bestehen.

## Konkrete Abnahme nach koordinierter Umsetzung

1. IDs 1–4 bleiben gespeichert lesbar, ID5 erzeugt eindeutig das Kommandoschiff.
   Ein Test unterscheidet HullId2 von altem AssetIndex2, um eine Arche-Verwechslung
   zu verhindern.
2. Zwei gültige Entwürfe desselben Rumpfs mit Kinetik beziehungsweise Raketen
   zeigen unterschiedliche Teile; ein Kernwechsel aktualisiert Vorschau und
   Katalogwerte. Gespeicherte Slot-IDs bleiben nach erneutem Öffnen gleich.
3. Gesperrte Technologie kann keinen gültigen Entwurf oder gebautes Schiff
   erzeugen. Die UI erklärt den Grund und verliert den bearbeiteten Entwurf nicht.
4. Keine fest eingebackenen Waffen zusätzlich zu gewählten Modulen; keine
   schwebenden Teile, verdeckten Mündungen oder falsch gespiegelten Normals.
   Blau-/Orange-Zuordnung bleibt auf jedem Materialslot korrekt.
5. Tatsächliche Export- und Unreal-Zahlen prüfen die vollständige belegte
   Baugruppe. Hero-, Seiten-/Drauf- und LOD2-Ansichten werden betrachtet;
   Kommando- und Waffenpunkte bleiben an allen Detailstufen passend.
6. Im gepackten Windows-Build funktionieren Drehen/Zoom/Modulwechsel auch bei
   pausierter Simulation. Im geschlossenen Designer entstehen keine Captures.
   Eine Gefechtsszene zeigt denselben Entwurf und verwendet dessen Mündungspunkte.
7. Capture-Zeit, Zahl der Komponenten/Instanzgruppen, Speicher und Framezeiten
   in einer festgelegten größeren Flotte messen. Die bisherigen FPS-Ergebnisse
   gelten nicht automatisch für diese neue Ausrüstungs- und Vorschauvariante.
