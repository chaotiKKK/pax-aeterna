# Runtime-Review des ersten Modern-Pax-Ausbaus

Stand: 16.11.2026. Diese Referenz dokumentiert den geprüften Quellstand und die vorhandenen Testbelege. Der erste feste v2-Vergleich mit je drei Läufen ist unabhängig anhand der Rohdaten nachgerechnet, gilt nach der anschließenden Beleuchtungskorrektur aber als Zwischenstand. Neue Kandidatenmessung, Windows-Paket und sichtbare Paketabnahme werden von Root separat abgeschlossen; sie sind hier noch nicht als bestanden eingetragen.

## Umfang und Bewertungsgrundlage

Geprüft wurden die Laufzeitpfade für Galaxie, Systemfokus, HUD, Gefechtsstart, Tempo, Überspringen und Rückkehr sowie die Instrumentierung des festen 1080p-Szenarios. Maßgeblich sind der freigegebene [Entwurf](../superpowers/specs/2026-11-16-modern-pax-quality-design.md), der [Ausbauplan](../superpowers/plans/2026-11-16-modern-pax-quality.md) und die tatsächlichen C++-Quellen. Die Asset- und Importabnahme ist gesondert in [der Asset-Abnahme](2026-11-16-asset-acceptance.md) dokumentiert.

Das ist ein erster durchgehender Spielabschnitt. Vollständiger LAN-Transport, eine umfassende Wirtschaftsüberarbeitung und ein Android-Gerätenachweis gehören nicht zu dieser Windows-Abnahme.

## Implementierte Laufzeitverträge

| Bereich | Verhalten | Regressionen |
| --- | --- | --- |
| Kamera | Orbit, Pan und Zoom aktualisieren sofort die sichtbare Camera-Komponente. Negativer Pitch entspricht der Ansicht oberhalb der Karte. | `Pax.Interaction.Camera.Applied` |
| Szenenaufbau | Wiederholte Einrichtung verwendet dieselbe Karte, Auswahl, Kamera, Beleuchtung und Render-Pipeline; vorhandene Navigation bleibt erhalten. | `Pax.Interaction.Scene.Reuse`, `Pax.Interaction.Demo.Reuse` |
| Navigation | F und Stern-Doppelklick fokussieren das ausgewählte System bei etwa 4500 cm. Pos1 stellt den Überblick bei 110000 cm und Pitch −55° wieder her. Eingaben werden einmal je InputComponent gebunden. | `Pax.Interaction.Navigation.FocusSelected`, `.Overview`, `.KeysOnce` |
| Auswahl und Details | Ein Auswahlstrahl akzeptiert nur die Stern-Komponente. Touch-Pixel werden zu einem Weltstrahl deprojiziert. Detailabstand verwendet die Camera-Komponente; Systemwechsel baut die Planeten am neuen Stern auf. | `Pax.Interaction.Selection.Component`, `Pax.Quality.SystemSwitch`, vorhandene Auswahl-/Planetentests |
| HUD | Rahmen erhalten ihre Canvas-Position nach dem Einhängen. Texte umbrechen; Panels beschneiden ihren eigenen Inhalt. Das HUD bleibt im durchgehenden Spielpfad an dieselbe Session gebunden. | `Pax.Quality.Hud.Layout`, vorhandene HUD-/Paneltests |
| Gefechtsdarstellung | Spiel und LookDev verwenden Produktionsmeshes. Die Fraktions-MID wird auf alle Materialslots der Flotten angewandt. Effekte verwenden lokale Koordinaten. | `Pax.Quality.BattleAssets`, `Pax.Quality.BattleEffects`, vorhandene Asset-/Materialtests |
| Wiedergabe | Pro Wiedergabe gibt es höchstens einen Abschluss. Wiederholtes oder rekursives Skip dupliziert weder Runden noch Zerstörung. Ein Callback-Neustart verwirft den alten Aufrufstapel. Leere Protokolle schließen regulär ab. | `Pax.Battle.Lifecycle.SkipIdempotent`, `.SkipReentry`, `.EmptyCompletion`, `.CallbackRestart`, `.CompletionReplay`, `.SkipReplacement` |
| Effektpool | Emissionen überschreiten 200 Instanzen nicht. Lebensdauern bleiben bei stabiler und Swap-Entfernung an ihren eigenen Transform gekoppelt. Neustart und Abschluss entfernen alte Effekte. | `Pax.Battle.Lifecycle.EffectLifetimeSwap`, `.EffectEviction` |
| Rückkehr | Natürliches Ende und Skip geben die strategische Kamera frei. Der Ergebnistext bleibt erhalten; der abgeschlossene Sequenz-Actor wird ausgeblendet und sein Pointer bleibt für bestehende Aufrufer gültig. | `Pax.Interaction.Battle.Return`, `Pax.Interaction.Demo.Finish` |
| Vorplatzierte Pipeline | `SpawnFor` initialisiert auch einen bereits vorhandenen Pipeline-Actor, ohne den Hintergrund beim nächsten Aufruf zu duplizieren. | `Pax.Render.Lifecycle.ExistingBackdrop` |

Die Interaction-Rückkehrtests verwenden einen `FEditorScriptExecutionGuard`, weil nicht initialisierte Editor-Welten Actor-`ProcessEvent` sonst unterdrücken. Das ermöglicht den echten dynamischen Callback im Test und ersetzt keinen Produktionspfad.

## Ablauf für die sichtbare Windows-Abnahme

1. Die normale Karte `/Game/Pax/Maps/Galaxy` starten. Ein Sternklick wählt das System und aktualisiert das Systempanel.
2. F drücken oder den Stern doppelklicken. Die Kamera fokussiert das System; im Nahbereich erscheinen die Planeten. Pos1 kehrt zum Galaxieüberblick zurück.
3. Im rechten Panel **Taktik-Karten** auf **Halten**, **Durchbruch** oder **Schirm** klicken. Diese drei Taktikbuttons starten das Gefecht unmittelbar; es gibt keinen zusätzlichen Startbutton und keine separate Gefechtstaste.
4. Während der Sequenz **Tempo 1x** verwenden: Der Button wechselt zwischen 1x, 2x und 4x. **Überspringen** beendet dieselbe laufende Sequenz.
5. Sowohl Skip als auch natürliches Ende müssen zur vorherigen strategischen Ansicht zurückkehren. Ergebnistext und Rundenzustand bleiben lesbar. Anschließend Pos1, erneute Auswahl und Fokus prüfen.

Der aktuelle Simulations-Slice wählt Gefechtsflotten global nach Fraktion. `FSimFleet` hat noch keine Systemposition. Der gewählte Stern bestimmt die sichtbare Verankerung; die bisherige Standard-Combat-ID 0 bleibt für den Defaultlauf erhalten, damit dessen Zufallsfolge nicht unbeabsichtigt wechselt. Eine tatsächliche räumliche Flottenverlegung wird hier nicht behauptet.

## Vorliegende Testbelege

Der neueste Bericht [final-light-automation/index.json](../../Saved/QualityUpgrade/tests-green/final-light-automation/index.json) enthält zum geprüften Zeitpunkt **64 erfolgreiche Tests, keinen Fehlschlag, keinen ausstehenden oder laufenden Test**. Davon sind 63 ohne Warnung erfolgreich. Die einzige Warnung stammt aus `Pax.Session.Facade`, das absichtlich den unbekannten Gebäudetyp 99 abweist; sie ist kein Shader- oder Assetfehler. Der vorherige [63-Test-Lauf](../../Saved/QualityUpgrade/tests-green/release-automation/index.json) und der [62-Test-Lauf](../../Saved/QualityUpgrade/tests-green/final-automation/index.json) bleiben als Zwischenbelege erhalten.

Rotzustände wurden vor den jeweiligen Implementierungen aufgezeichnet, darunter [Wiedergabe- und Pipeline-Review](../../Saved/QualityUpgrade/tests-red/review-automation/index.json) und [Fokusnavigation](../../Saved/QualityUpgrade/tests-red/navigation/index.json). Die unabhängige Lifecycle-Nachprüfung fand nach den Korrekturen keinen konkreten Produktionsblocker. Die dabei gefundenen Lücken für Poolüberlauf und Ersatzwiedergabe innerhalb von Skip sind anschließend durch zusätzliche Fälle abgedeckt worden.

Im abschließenden Quellreview fiel die Orientierung der Sternnamen auf: Die ursprüngliche Textbasis lag zwar oberhalb der Karte, drehte die Glyphen aber in der Standardansicht ungefähr um 90°. Der zusätzliche Test `Pax.Interaction.Map.LabelFacing` wurde mit der Orientierungsversion im [Rotlauf](../../Saved/QualityUpgrade/tests-red/label-facing/index.json) als Fehlschlag bestätigt. Die korrigierte Version verwendet die aktive Camera-Komponente für Normale und Hochrichtung und skaliert über Sichttiefe, FOV und Viewportbreite auf ungefähr 17 Pixel. Weltgrößen sind auf 32 bis 3200 begrenzt; eine kleine Änderungsschwelle vermeidet Glyphen-Neuaufbau bei Bewegungen unterhalb eines Pixels. Die Größenprüfungen für Überblick und Fokus wurden nach der Orientierungsversion ergänzt; der abschließende 63-Test-Lauf bestätigt Orientierung und Größe gemeinsam als erfolgreich.

Die drei vorhandenen LookDev-Captures unter `Saved/QualityUpgrade/captures` zeigen Material-/Assetbühnen. Insbesondere `map.png` ist kein Beleg für das vollständige spielbare Galaxy-HUD. Dafür ist die sichtbare Prüfung des gepackten Spiels erforderlich.

Anschließend zeigte die tatsächliche Runtime-Aufnahme des ersten v2-Kandidaten deutlich dunklere Flotten als die LookDev-Referenz. Der Test `Pax.Render.Lifecycle.SharedLighting` bestätigt im [Rotlauf](../../Saved/QualityUpgrade/tests-red/shared-light/index.json), dass Runtime und LookDev zuvor getrennte direkte Beleuchtung verwendeten. Die gemeinsame Beleuchtung ist jetzt implementiert: ein wiederverwendeter Licht-Actor mit Key sowie schattenlosem Fill und Rim; Runtime, LookDev und Screenshot-Helfer verwenden denselben Aufbau. Die bisherigen reflektierten LookDev-Lichtfelder bleiben als Referenzen auf diese gemeinsamen Komponenten erhalten. Der unabhängige statische Nachreview fand keinen konkreten Compile-/Laufzeit-/Ownership-Blocker. Der native Grünlauf im neuesten 64-Test-Bericht bestätigt `Pax.Render.Lifecycle.SharedLighting` gemeinsam mit der vollständigen Suite als erfolgreich.

## Vertrag der Vergleichsmessung

Das Szenario heißt `Pax.Demo.FixedBattle.v2`. Es installiert sofort ein festes Acht-Runden-Protokoll und eine eigene absolute Kamera bei `[-9000, -13000, 11500]` mit Fokus `[0, 0, 2000]` und 50° FOV. Das Vorhandensein genau einer Sequenz, eines CameraManagers und eines echten 1920×1080-Viewports wird geprüft. Ohne korrektes Szenario gibt es nach begrenzter Wartezeit einen Fehlerstatus statt einer erfolgreichen Leerszenen-Messung.

Primäre und sekundäre Auflösung sind auf 100 Prozent gesetzt, dynamische Auflösung ist aus. JSON und CSV halten Frameintervalle, Game-/Renderthreadzeiten und verfügbare GPU-Zeiten fest. Das JSON enthält außerdem Viewport, Engineversion, CPU/GPU und die Render-CVars. Ein geändertes Profil am Ende macht den Lauf ungültig. Die Screenshot-Aufnahme erfolgt in der Aufwärmphase.

Die Instrumentierungsquelle hat SHA-256 `DF6CDA3419CF32D806B763EF98568F38C138345209B0CE7B47D3BBF5D580AC2C`. Die identische Baseline-Kopie ist in [benchmark-v2-provenance.json](../../Saved/QualityUpgrade/BaselineProject/benchmark-v2-provenance.json) festgehalten. Frühere Messungen mit versionsabhängiger Dolly-Kamera und anfänglichem Demo-Protokoll sind vorläufige Daten und dürfen den fairen v2-Vergleich nicht ersetzen.

Die Messgrenze sind Engine-Frameintervalle mit asynchronen CPU-/GPU-Werten. Offscreen-Messungen sind kein Nachweis der Display-Präsentationslatenz. Der Vergleich gilt für das feste Gefechtsszenario auf der angegebenen Hardware; er ersetzt keine Messung einer vollständigen Partie, der Galaxienavigation oder des gepackten Spiels.

## Zwischenstand des festen v2-Vergleichs vor der Beleuchtungskorrektur

Der Bericht [comparison-v2.json](../../Saved/QualityUpgrade/benchmarks/comparison-v2.json) vergleicht drei Baseline- und drei Kandidatenläufe mit je zehn Sekunden Aufwärmzeit und ungefähr 60 Sekunden Messung. Diese erste Kandidatenfassung hat die anschließende Beleuchtungskorrektur noch nicht enthalten und ist deshalb kein abschließender Performancenachweis des letzten Quellstands. Alle sechs Profile und Kameradaten stimmen überein: 1920×1080, native 100-Prozent-Auflösung, dieselbe UE-Version, Ryzen AI 7 350 und NVIDIA GeForce RTX 5070 Laptop GPU. Die Rohdaten umfassen 36.176 Baseline- und 43.414 Kandidatenframes.

| Messgröße | Baseline | Kandidat | Einordnung |
| --- | ---: | ---: | --- |
| Median der mittleren FPS je Lauf | 201,926028 | 240,490271 | +19,0982 % |
| p95 der gepoolten Frameintervalle | 6,023902 ms | 5,014800 ms | −16,7516 % |
| Median des Renderthread-p95 je Lauf | 5,980300 ms | 5,013900 ms | geringer |
| Median des GPU-p95 je Lauf | 4,759800 ms | 3,917000 ms | geringer |
| Median des Gamethread-p95 je Lauf | 2,853300 ms | 3,044800 ms | etwa 6,7 % höher |

Die Kandidatenläufe haben einzeln Frame-p95 von 4,929200, 5,028602 und 5,086802 ms. Bereits die Baseline und ebenso alle Kandidaten liegen bei dieser Kennzahl unter dem 60-FPS-Budget von 16,667 ms. Das ist eine Aussage über das p95 des festen Szenarios; sie behauptet weder eine Mindestbildrate für jeden Frame noch eine vollständige Spielabnahme. Die Verbesserung lässt sich dem gesamten geänderten Szenen- und Renderingstand zuordnen, nicht isoliert einer einzelnen Codekorrektur.

Im unabhängigen Rohdatencheck wurden die JSON-Felder für Stichproben, gültige GPU-Samples, Messdauer, mittlere FPS und sämtliche Frame-/CPU-/GPU-Perzentile aus allen sechs CSV-Dateien nachgerechnet. Sie stimmen innerhalb der Ausgabepräzision überein; die gepoolten Perzentile und Prozentänderungen stimmen ebenfalls mit dem Vergleichsbericht überein. Sämtliche Frameintervalle sind positiv und alle numerischen Samples endlich. Die 24 im Bericht erfassten SHA-256-Werte für JSON, CSV, PNG und Log stimmen mit den vorhandenen Dateien überein. Diese Hashes dokumentieren den Zustand beim Zusammenfassen; sie sind kein zuvor unabhängiger unveränderlicher Seal.

Der Auswerter [summarize_quality.py](../../Tools/ci/summarize_quality.py) prüft jetzt ebenfalls endliche beziehungsweise positive CSV-Werte, tatsächliche GPU-Sampleanzahl und die Übereinstimmung aller JSON-Timing-/FPS-Felder mit den CSV-Daten innerhalb von 0,001. Das schließt die im ersten Auswerterreview festgestellte Konsistenzlücke.

## Noch offene Abschlussnachweise

- [x] Der dokumentierte neueste 64-Test-Lauf ist ohne fehlgeschlagene, ausstehende oder laufende Tests vorhanden.
- [x] Wiedergabe-, Pool-, Pipeline- und Navigationskorrekturen sind implementiert und durch fokussierte Regressionen abgedeckt.
- [x] Ein unabhängiger Quellreview hat die überprüften Lifecycle-Verträge nachvollzogen.
- [x] Neueste LabelFacing-/Größenregression und vollständige Suite nach der letzten Labelkorrektur grün bestätigen.
- [x] Gemeinsame Beleuchtung im nativen Test und vollständigen Gesamtlauf grün bestätigen.
- [ ] Drei finale Kandidatenläufe nach der Beleuchtungskorrektur mit den drei gültigen v2-Baseline-Läufen vergleichen; Rohdaten, Profil und Messgrenzen beilegen.
- [ ] Windows Development cook/package erfolgreich abschließen und das entstandene Paket starten.
- [ ] Den oben beschriebenen Galaxy-/Fokus-/Gefecht-/Tempo-/Skip-/Rückkehrpfad im gepackten Spiel sichtbar prüfen und passende Bilder sichern.

Dieser Review hat keine Engine-, Build- oder Blender-Prozesse gestartet. Root besitzt die abschließenden Mess-, Paket- und Sichtprüfungen.
