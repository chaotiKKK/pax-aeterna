# Pax Aeterna – moderner Kampagnenausbau

Stand: 17. November 2026. **Abnahme läuft; noch keine finale Freigabe.**
Der vollständig ausgewertete native Prüfstand `modern-campaign-final-v3`
enthält 124 bestandene Tests: 123 ohne Warnung und einen mit erwarteter Warnung,
keine Fehler oder ausgelassenen Tests. Shipping-Build, gekochte Assets,
localhost-LAN und zwei Performance-Szenarien mit je drei Läufen sind für das
erste Shipping-Programm v1 belegt. Dessen erste sichtbare Bedienprüfung auf
dem rechten Monitor hat zugleich zwei reale Restfehler aufgedeckt: Schnelles
Strg+1 ruft eine Flotte ab, statt sie zuzuweisen; nach der Rückkehr ins
Titelmenü bleibt der eigenständige Auswahlring sichtbar.

Die Korrekturen werden gesondert geprüft. Ein neues Shipping-Paket v2, dessen
erneute Performance-Messung und sichtbare Nachprüfung sowie das abschließende
Delivery-ZIP sind noch offen. Die positiven v1-Nachweise bleiben erhalten und
gelten ausdrücklich für den unten angegebenen bisherigen EXE-Hash.

Das [Protokoll vom 16. November](2026-11-16-Abnahmebericht.md) dokumentiert den
historischen ersten, kleineren Ausbau. Seine Messwerte gelten für das damalige
Szenario und werden nicht als Messwerte dieses Kampagnenstands übernommen.

## Spielumfang

Die Galaxie ist der zentrale Spielbildschirm. System, Planet, Forschung,
Schiffswerft, Flotte, Reich und Gefecht sind damit verbunden. Die Kampagne läuft
in Echtzeit mit Pause, drei Tempostufen und konfigurierbarer Ereignispause.
Titelmenü, fünf Speicherslots, Optionen und ein Zwei-Spieler-LAN-Modus gehören
zum Spielabschnitt.

Die neue Spielauswahl enthält genau drei tatsächliche Katalograssen: Terraner,
Organische und Kristalline. Ein eigenes Volk verwendet eine dieser Basisrassen,
einen eigenen Namen und ein begrenztes Eigenschaftsbudget. Es gibt keine davon
unabhängige Schiffsstilwahl. Rasse, Forschungszugang und Schiffsgestaltung
bleiben verbunden. Alte Regelprofile bleiben für ältere Spielstände erhalten.
Die Werft zeigt die zugehörigen Rumpfklassen: 26 bei den Terranern, 16 bei den
Organischen und 15 bei den Kristallinen. Eigene noch nicht erforschte Klassen
bleiben sichtbar und gesperrt; fremde Rassenrümpfe werden ausgeblendet. Der
native Test `Pax.Campaign.UI.ShipyardRaceOffers` prüft diese Angebote für alle
drei Rassen und die erhaltene Legacy-Liste.

Der aktuelle Katalog enthält 270 Technologien, 147 Gebäude, 57 Rumpfklassen und
198 Statdefinitionen. Der Source-Snapshot hat SHA-256
`f34010c2abaccc671df14a2ba2998649b770d0fe40f2e77e0f9e3a6248a145e8`.
Die Originaldateien im Freebuff-Ordner werden ausschließlich gelesen; ein
Driftcheck vor der Auslieferung hält den verwendeten Stand fest.

Forschungsfortschritt, Bau, Entwurf, Schiffsbau, Umrüstung und Fähigkeiten
verwenden tatsächliche Voraussetzungen, Ressourcen und Simulationszeit.
Die vollständigen bezahlten Forschungsdurchläufe aller drei neuen Rassen
decken gemeinsam alle 270 Technologien, 147 Gebäude und 57 Rümpfe ab. Hinzu
kommen acht Kerne und 155 erzeugte Laufzeitmodule. Die Belegung einzelner
Statdefinitionen ist in `Forschungs-Verbraucher-Mapping.md` dokumentiert;
Katalogvorlagen werden ausdrücklich als solche ausgewiesen.

Die drei Schiffsgestaltungen besitzen eigenständige Geometrie und Materialien.
249 zusätzliche Blender-Meshes umfassen 57 Rümpfe, 45 Module und 147 Gebäude,
jeweils mit drei Detailstufen. 270 individuelle Forschungsbilder und eigene
Oberflächentexturen ergänzen die Darstellung. Gebaute Strukturen erscheinen
an ihrem tatsächlichen Planeten-, Orbital- oder Systemstandort.

## Bedienung und Holotisch

Linksklick wählt ein Schiff beziehungsweise eine Flotte aus. Ein gezogener
Auswahlrahmen und Umschalt ergänzen die Auswahl. Ein kurzer Rechtsklick
erteilt den passenden Bewegungs-, Reise- oder Angriffsbefehl. Rechtsziehen
dreht die Kamera; der Befehl entsteht erst beim Loslassen ohne Ziehgeste.
Strg+1–9 soll Gruppen zuweisen, 1–9 ruft sie ab. Der schnelle Strg+1-Fall des
ersten Shipping-Pakets ist als offener Hotfix unten dokumentiert; seine
Bedienabnahme ist noch nicht bestanden. Standortbezogene Flottenrauten
verwenden tatsächliche Mitglieder; Gruppierung verändert keine Position.

Die erweiterte Systemansicht zeigt einen geneigten Holotisch mit Raster,
animierten Umlaufbahnen, Höhenlinien, eigener Systemsonne, Gasringen,
Asteroiden und Infrastruktur. Kamerapresets, Planetensprünge und vier Filter
bleiben am unteren Rand. Der Sterninspektor und nähere Planetendaten stammen
aus dem gewählten System. Kamera und Darstellung laufen getrennt von der
autoritativen Simulation; eine Pause hält die gespeicherte Spielzeit an.

## Verifizierte Nachweise

| Prüfung | Tatsächlicher Stand |
|---|---|
| Vollständige native Regression, Prüfstand vor den sichtbaren Hotfixes | **124 Tests: 123 ohne Warnung + eine erwartete Warnung; 0 Fehler, 0 ausgelassen.** [v3-Report](../../Saved/QualityUpgrade/tests-green/modern-campaign-final-v3/index.json), erstellt 17.11.2026 um 03:33:02 laut Reportzeit; alle 124 Testeinträge tatsächlich ausgeführt. Der später entdeckte schnelle Strg+1-Fall wird durch eine neue Regression gesondert geprüft |
| Vorheriger vollständiger Prüfstand v2 | 123 Tests: 122 ohne Warnung + eine erwartete Warnung, 0 Fehler/ausgelassen; [unverändert erhaltener Report](../../Saved/QualityUpgrade/tests-green/modern-campaign-final-v2/index.json) |
| Rassen, Werft und UI im v3-Lauf | `RaceSetup`, `ShipyardRaceOffers`, `ExpandedResearchFlow`, `ResearchFilters`, `ResearchVisibleLayout`, `HoloSystemInstruments`, `SaveRoundtrip` und `SaveReplacement` bestanden; Beleg im vollständigen v3-Report |
| Controller und Flottendarstellung im v3-Lauf | `ControllerContextGesture`, **`ControllerFleetGlyphMarquee`**, `FleetHotkeys`, `WorldGlyphs`, `SystemGlyphs` und `FocusedStarIsolation` bestanden. Beide Review-Regressionsfälle – fremde Werftangebote und unvollständige Rahmenauswahl einer sichtbaren Kohorte – sind damit nach tatsächlichem RED nativ grün |
| Enginefreie MSVC-Programme | **8/8 CTest-Programme bestanden**, einschließlich der drei vollständigen bezahlten Rassen-Forschungsdurchläufe; [vollständiges Log](../../Saved/QualityUpgrade/race-basis-msvc/all-eight-final.log), Ergebnis `union=270 buildings=147 hulls=57 cores=8 modules=155`, keine Fehler |
| Portable Python-Prüfungen | **108/108 bestanden**, Laufzeit 14,817 Sekunden; [vollständiges Shipping-Prüflog](../../Saved/QualityUpgrade/tests-green/python-shipping-final-20261117T041709_06cce116.log), Abschluss `Ran 108 tests` und `OK`. Der [vorherige 95er-Lauf](../../Saved/QualityUpgrade/tests-green/python-final-95.log) bleibt erhalten |
| Solarmaterialien v6 | Staging, produktive Promotion und Validierung erfolgreich; [Importlog](../../Saved/QualityUpgrade/solar-material-import-v6.log), [Receipt mit `success=true`](../../Saved/PaxImport/solar_20261117T031405_a06b9d77.json). Materialprüfung ersetzt keine abschließende Bildabnahme |
| Runtime-Assetprüfung im Editor | **260/260 Assets** geladen und geprüft, keine Fehler; [Receipt](../../Saved/QualityUpgrade/runtime-assets-editor-v2.json). Dieser Receipt ist ausdrücklich `shipping=false`, keine Cook- oder Paketladeprüfung |
| Effektive Cook-Konfiguration | Prüfung der tatsächlichen Editor-/Cooker-Klassenvorgaben bestanden, Konfiguration unverändert; [Receipt](../../Saved/QualityUpgrade/release-settings/20261117T013028_674382.json). Tatsächlicher Shipping-Cook und Assetladen sind durch die folgenden separaten Paketnachweise belegt |
| Erweitertes echtes localhost-LAN im Editor | Host und Client mit `pass=true`; [Host](../../Saved/QualityUpgrade/lan-expanded-editor-v1/Host.final.json), [Client](../../Saved/QualityUpgrade/lan-expanded-editor-v1/Client.final.json). Geprüft sind Identität, eigene Befehle, Fremdbefehlsablehnung, autoritative Synchronisierung, Pause/Fortsetzen, Laden einer neuen Generation und Verbindungsabbruch |
| Shipping-v1 BuildCookRun | **Erfolgreich**, 83 Codeaktionen, 304,23 Sekunden BuildCookRun; `BUILD SUCCESSFUL`, AutomationTool-Exitcode 0 im [UAT-Log](../../Saved/QualityUpgrade/shipping-final-uat.log). Das ist der Build vor den beiden sichtbaren Hotfixes |
| Runtime-Assetprüfung im Shipping-v1-Paket | **260/260 gekochte Assets bestanden**, 0 Fehler, 0,582703 Sekunden; [Audit-Receipt v2](../../Saved/QualityUpgrade/runtime-assets-shipping-v2.json) mit `valid=true`, `shipping=true`, `requiresCookedData=true`. Der [Audit-Runner v2](../../Saved/QualityUpgrade/runtime-assets-shipping-v2.PSScriptRunner.log) bestätigt das tatsächliche Prozessende, Exitcode 0 und den SHA-256 der ausgeführten EXE. Auditlauf v2 bezeichnet hier weiterhin die Shipping-v1-EXE |
| Erweitertes echtes localhost-LAN im Shipping-v1-Paket | Host und Client mit **`pass=true`**; [Shipping-Host](../../Saved/QualityUpgrade/lan-expanded-shipping-v1/Host.final.json), [Shipping-Client](../../Saved/QualityUpgrade/lan-expanded-shipping-v1/Client.final.json). Host-Szenario 6,287 Sekunden; eigene Befehle, Fremdbefehlsablehnung, Synchronisierung, Pause/Fortsetzen, Ladegeneration und Abbruchverhalten geprüft |
| Eingefrorener Quell- und Contentstand von Shipping v1 | 593 Dateien aus Source, Konfiguration, Katalog und kanonischen Laufzeitassets im [Release-Seal](../../Saved/QualityUpgrade/release-source-seal.json). Der damalige Hashvergleich nach dem Cook meldete alle 593 unverändert. Der spätere Hotfix-Quellstand ist damit nicht als identisch behauptet |
| Abschließendes Editor-Einzelbild | [Home-/Holotischbild](../../Saved/QualityUpgrade/benchmarks/holo-readability-final-editor/run-1.png) nach v3 visuell abgenommen. Ein Einzelbild ist kein Beleg für eine vollständige sichtbare Paketbedienprüfung oder eine Drei-Läufe-Messung |
| Performance von Shipping v1 | Zwei Szenarien mit je drei Läufen vollständig ausgewertet; [v1-Zusammenfassung](../../Saved/QualityUpgrade/benchmarks/shipping-final-summary.json), `valid=true`, alle sechs Läufe unter dem Frame-p95-Budget. Gilt für EXE `b7e9…`, nicht für den kommenden Hotfix-Build; Messwerte und Grenzen siehe unten |
| Erste sichtbare Bedienprüfung von Shipping v1 | Durchgeführt und regulär über das Spielmenü beendet; [QA-Protokoll](../../Saved/QualityUpgrade/visible-shipping-qa-v1.json). Die konkret bestandenen Schritte und zwei offenen Befunde stehen unten; keine pauschale Vollabnahme |
| Neuer Hotfix-Stand und Shipping v2 | Native Regression für schnelles Strg+1 läuft; neue Paketierung, erneute Performance-Serie und sichtbare Nachprüfung noch offen |
| Delivery-ZIP und Archiv-SHA-256 | Noch nicht abgeschlossen |

Das erste geprüfte Paket v1 liegt unter
`Saved/QualityUpgrade/Packages/ModernPax-Windows-Final-2026-11-17/Windows`.
Der Assetaudit hat dessen tatsächliche
`PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe` ausgeführt, nicht den
Editor oder nur den kleinen Start-Launcher. Sein Runner hält den EXE-SHA-256
`b7e9d93a57169d26af411e35676f27649b48cf513f858b5db70937a78302287b`
fest. Der frühere Shipping-Assetaudit v1 enthielt bereits einen positiven
JSON-Befund; als vollständiger Prozessnachweis wird hier ausdrücklich v2 mit
abgewartetem Exitcode verwendet.

Der Release-Seal verwendet für die Liste der 593 eingefrorenen Dateien den
zusammengesetzten Hash
`9c17923399d3077998857c9e87bcdf0af2ee6c7826c4a25ebe7dae0cd4c4aa76`.
Dieser Seal-Hash ist weder der Hash der Manifestdatei selbst noch ein
Archivhash. Ein abschließender ZIP-Hash wird erst nach Erstellung und Prüfung
des Delivery-Archivs ergänzt.

## Erste sichtbare Shipping-Bedienprüfung und offene Hotfixes

Die erste Prüfung wurde mit dem tatsächlichen Shipping-v1-Programm
`b7e9d93a57169d26af411e35676f27649b48cf513f858b5db70937a78302287b`
ausschließlich auf dem rechten physischen Monitor durchgeführt. Grundlage ist
das [gesonderte QA-Protokoll](../../Saved/QualityUpgrade/visible-shipping-qa-v1.json).
Es dokumentiert beobachtete Bildschirme und Eingaben; Screenshot-Payloads wurden
nicht als Dateien gespeichert.

| Tatsächlich ausgeführter Bedienweg | Beobachtung |
|---|---|
| Titel → Neues Spiel → Rasse/eigenes Volk | Genau drei Rassenpresets sichtbar; Custom-Basisdropdown mit Terranern, Organischen und Kristallinen, keine unabhängige Rumpfstilwahl |
| Kristalline Kampagne beginnen → Space → F | Partie gestartet, manuelle Pause per Space, animierter System-Holotisch per F geöffnet |
| Linke Maustaste halten und Rahmen um beide Starter ziehen | Zwei tatsächliche eigene Schiffe ausgewählt |
| Werft → Entwurf → eigenen Entwurf speichern | Rassengebundene Rumpfangebote und tatsächliche Kristallvorschau sichtbar; eigener Entwurf Nr. 5 gespeichert |
| Werft → Bau & Umrüstung | Bau und Umrüstung bei fehlender Werft mit effektiver Kapazität 0 Slots korrekt gesperrt, Grund sichtbar. Damit ist die Sperre geprüft; ein fertiger Schiffsbau wurde in diesem manuellen Lauf nicht behauptet |
| Planet öffnen | Tatsächliches Fissionskraftwerk Stufe 1 und Forschungslabor Stufe 1 sichtbar |
| Forschung starten → Fortschritt abwarten → Forschung pausieren | Projekt mit 205 FP Kosten gestartet, tatsächlicher Stand 1,92 FP erreicht; Forschung separat pausiert, während die Simulation weiterlief |
| Leeren Testslot 1 speichern → laden → Ersetzen bestätigen | Tatsächliche Bestätigung angezeigt; nach dem Laden blieben kristalline Rasse, 1,92 FP Fortschritt und Forschungspause erhalten |
| Spielmenü → Beenden → bestätigen | Spiel regulär geschlossen; anschließend keine Spielprozesse oder -fenster mehr vorhanden |

Der Lauf verwendete ausschließlich das isolierte Benutzerverzeichnis
`Saved/QualityUpgrade/visible-shipping-user`. Der dortige
[Testspielstand in Slot 1](../../Saved/QualityUpgrade/visible-shipping-user/Saved/SaveGames/Campaign/slot-1.paxsave)
ist 3.764 Byte groß; persönliche Spielstände wurden nicht verwendet oder
überschrieben.

Zwei Befunde bleiben bis zur Nachprüfung ausdrücklich offen:

- **Schnelles Strg+1:** Im sichtbaren Shipping-Lauf wurde Abruf statt Zuweisung
  ausgelöst. Die UE-Eingabeursache ist untersucht; die neue native Regression
  verwendet echte `InputKey`- und `ProcessInputStack`-Pfade. Deren RED-Lauf und
  anschließende Korrektur/Prüfung laufen separat. Die vorherigen grünen
  Bindungs- und Delegateprüfungen belegen diesen schnellen Tastaturpfad nicht.
- **Auswahlring im Titel:** Nach Rückkehr aus einer Partie blieb der
  eigenständige Auswahlring über dem Titel sichtbar. Eine gezielte
  Sichtbarkeitskorrektur in der Kampagnenpräsentation ist geschrieben; erneuter
  Build und sichtbare Kontrolle im neuen Paket stehen aus.

Die Desktop-Eingabeschnittstelle hat in diesem Lauf keine rechte
Mausziehgeste nachgestellt. Orbitverteidigung war sichtbar und freigeschaltet;
ihre tatsächliche Ausführung wird durch die separaten automatisierten Tests
belegt, nicht aus dem bloßen sichtbaren Angebot abgeleitet.

Die einzige Warnung der vollständigen v2- und v3-Läufe stammt aus `Pax.Session.Facade`:
`PaxSession: unbekannter Gebaeudetyp 99`. Sie gehört zum absichtlichen
Negativfall für einen unbekannten Gebäudetyp. In diesen Läufen gab es keine
weiteren Warnungen. Die zwischenzeitliche HTTP-Warnung eines engeren
Werft-Testlaufs war der Internetverbindungstest des Unreal-Editor-Startbildschirms
und wird nicht mit der erwarteten Facade-Warnung der vollständigen Läufe verwechselt.

Die spätere Controller-Regression `ControllerFleetGlyphMarquee` wurde vor der
Korrektur tatsächlich rot ausgeführt: Ein echter Klick auf die sichtbare Raute
wählte zwei reale Mitglieder, ein Rahmen nur eines, weil die hinter der Kamera
liegende Hülle vor der Glyphprojektion herausgefiltert wurde. Die Produktion
verwendet jetzt die sichtbare Raute vor dem Hüllen-Fallback. Die native
Wiederholung ist im vollständigen v3-Report **bestanden**, ohne eigene Warnung
oder Fehler. Der Test belegt denselben tatsächlichen Kohortenumfang bei Klick
und Auswahlrahmen, auch wenn eine Mitgliederhülle vollständig hinter der
Kamera liegt.

Die nativen RED-Berichte bleiben erhalten; erwartete Fehler werden nicht durch
nachträgliches Ändern eines Prüfberichts in bestandene Tests umgeschrieben.

## Messung und Grenzen

Die [vollständige v1-Auswertung](../../Saved/QualityUpgrade/benchmarks/shipping-final-summary.json)
enthält je drei Läufe mit zehn Sekunden Aufwärmen und 30 Sekunden Messzeit.
Gemessen wurde die echte Shipping-v1-EXE `b7e9…` auf Ryzen AI 7 350 und RTX 5070
Laptop GPU, native 1920×1080-Auflösung, alle Qualitätsstufen Epic/3,
Auflösungsskalierung 100 %, dynamische Auflösung, VSync und FPS-Limit aus.
Die Auswertung prüft CSV-/JSON-Werte, tatsächlich fortschreitende Simulation,
EXE-Hash und die getrennt gekennzeichneten PowerShell-Runner mit Exitcode 0.
Shipping unterdrückt normale UE-Logs; Runner-Protokolle werden deshalb nicht
als Engine-Logs ausgegeben.

| Ausschließlich Shipping v1 vor den Hotfixes | Erweiterter Heimat-Holotisch | System mit 64 Schiffen |
|---|---:|---:|
| Läufe / ausgewertete Frames | 3 / 23.720 | 3 / 12.839 |
| Median der mittleren FPS pro Lauf | 264,63 | 147,83 |
| Framezeit p50, alle Frames | 3,789 ms | 6,727 ms |
| Framezeit p95, alle Frames | 4,305 ms | 9,064 ms |
| Framezeit p99, alle Frames | 4,572 ms | 10,846 ms |
| Schlechteste einzelne Lauf-p95 | 4,352 ms | 10,293 ms |
| Prozess-RAM, Median | 786 MiB | 799 MiB |

Alle sechs v1-Läufe unterschritten das p95-Budget von 16,667 ms. Das
Heimatszenario enthält vier tatsächliche Expanded-Schiffe, davon zwei im
fokussierten/ausgewählten System, zwei fertig dargestellte Heimatgebäude und
den Holotisch. Das 64-Schiffe-Szenario verwendet eine bezahlte Legacy-Regelfixture
mit 32 Schiffen je Reich, 32 fokussierten/ausgewählten Schiffen und Domainformat 3.
Es misst ausdrücklich keine 64 erweiterten Rassenschiff-Assemblies oder große
späte Expanded-Kampagne. Es gibt keinen äquivalenten Baselinevergleich und
keine behauptete prozentuale Verbesserung.

Für den kommenden Hotfix-Build v2 wird eine neue Serie benötigt; die obigen
Werte werden nicht auf dessen neuen EXE-Hash übertragen. Bild- und sichtbare
Bedienprüfungen erfolgen zusätzlich; vorhandene Objekte allein belegen keine
gute Lesbarkeit oder korrekte Tastatureingabe.

Die noch nicht freigegebenen ersten Home-Bilder sind visuelle RED-Evidenz.
Ihre hohen FPS werden nicht als Abnahme der endgültigen Darstellung verwendet.
Historische Geschwindigkeitsvergleiche vor dem Forschungs-/Holotischumfang
werden nicht auf das finale Paket übertragen.

Die Messung erfasst Offscreen-Engine-Frameintervalle und asynchrone CPU-/GPU-
Zeiten, keine physische Display-Präsentationslatenz. Kontrolliertes localhost-
LAN belegt noch keine Verbindung zwischen zwei physischen Rechnern, instabile
Netze oder beliebige Latenzen. Der Ausbau ist ein spielbarer moderner
Kampagnenabschnitt; eine vollständige AAA-Produktion oder Leistungsgarantie
für beliebige Galaxien und Hardware wird damit nicht behauptet.

Sichtbare Bedienprüfungen werden ausschließlich am rechten physischen Monitor
ausgeführt. Fremde Prozesse, originale Freebuff-Daten und persönliche
Spielstände bleiben erhalten. Es wurden keine kostenpflichtigen Assetdienste
genutzt und keine Commits oder Veröffentlichungen vorgenommen.
