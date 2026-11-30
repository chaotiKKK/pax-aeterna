# Fleet Console UI Implementation Plan

**Goal:** Die neue Bild- und Textvorgabe als bedienbares Pax-Interface auf Windows und Android umsetzen und zusammen mit Sector Survival 0.6.9 prüfen.

**Architecture:** Die bestehende behaltene UMG-Struktur bleibt zuständig für Navigation und Befehle. Gemeinsame Theme-Tokens und ein nativer Slate-Button zeichnen die metallische Oberfläche. Radar und Aktionsleiste nutzen die tatsächliche Kampagnenselektion und vorhandene Befehlsprüfung.

**Tech Stack:** Unreal 5.8.3, C++/UMG/Slate, vorhandene lizenzierte Runtime-Schriften, Shipping Windows und Android.

**Spec:** Nutzeranlage `C:/Users/HP/.codex/attachments/216a1ea3-3e8a-4633-b709-fee1ccd16f4a/Eingefügter Text.txt` und beide Referenzbilder. Ergänzt den bereits beauftragten vollständigen UI-Umbau. Pax-Name, ISS-Titelszene, Echtzeit und treibstofffreie Bewegung bleiben Produktentscheidungen.

- [ ] Zentrale Palette exakt nach Void/Hull/Recessed/Cyan/Gold/Hostile/Ready vereinheitlichen; zweites Atlas-Design behalten.
- [ ] Buttons mit geometrischen Fasen, Licht von oben links, Statusstreifen und unterscheidbaren Hover/Pressed/Disabled/Focus-Zuständen zeichnen. Native Eingabe, Touch und Fokus beibehalten.
- [ ] Display, Fließtext und feste Ziffernbreiten über bereits verfügbare Runtime-Schriften trennen; Kennzahlen mit Mono darstellen.
- [ ] Titel links mit lesbarer Navigation, kompakte globale Navigation mit klaren Labels, Telemetrie oben und Auswahl rechts anordnen.
- [ ] Radar unten links und tatsächlich ausführbare kontextsensitive Befehle unten mittig ergänzen; gesperrte Befehle erklären.
- [ ] Retained-Widget- und Navigationsregressionen, UI-Skalierung, beide Designs und reale Screenshots prüfen. Keine Tick-Neuerstellung oder dekorativen Scheinfunktionen.
- [ ] Vollständige native Regression, Paket- und Performanceprüfungen nach den UI-Änderungen wiederholen.

Die Referenzen liefern die metallische Formensprache und Statuslogik. Die zentrale Sternenkarte erhält weiterhin den größten Flächenanteil; der große dekorative Titelblock der Bilder wird während des Spiels nicht eingeblendet. Orbit-/Reiseplanung mit Treibstoff wird entsprechend der früheren ausdrücklichen Nutzervorgabe nicht eingeführt.
