# Kampagnenausbau – Umsetzungsplan

Spec: `2026-11-16-campaign-flow-design.md`. Der aktuelle Asset-/Interaktionsstand
ist mit66erfolgreichen Unreal-Tests gesichert; die finalen Leistungs- und
Paketnachweise werden nach dem jetzt erweiterten Funktionsumfang erneuert.

- [x] Vorhandene Regel-, UI-, Speicher- und Netzwerkwege unabhängig prüfen.
- [x] Flaggschiffbegriff mit Nutzer klären und verbindlichen Ablauf festhalten.
- [x] Gemeinsame C++-Kampagnen-/Session-Schnittstellen festlegen.
- [x] Enginefreien Katalog und Kampagnenzustand mit Besitzer-/Planetenbezug bauen.
- [x] Negative Aktionen, Forschungsverfügbarkeit, Energie, Aufträge und Designrevisionen testen und implementieren.
- [x] Spezies und eigenes Punkteprofil sowie feste Zeit-/Gefechtsschritte implementieren und testen.
- [x] Vollständigen begrenzten Zustands-Codec mit korrupten Eingaben und Fortsetzung prüfen.
- [ ] Titel-/NeuesSpiel-/Laden-/Speichern-/Optionen-/Mehrspielerrahmen implementieren.
- [ ] Galaxie, Planet, Forschung, Werft/Konfigurator, Flotten und Gefecht als eigene Seiten anbinden.
- [ ] Session-Uhr, getrennte Pausegründe, Autopause und tatsächliche Planetenauswahl integrieren.
- [ ] Schiffsvorschau/Module/Flaggschiff und Live-Gefecht an tatsächliche Kampagnendaten binden.
- [ ] Serverautoritative LAN-Befehle und Kampagnensnapshots über Client-besessene Verbindung integrieren.
- [ ] Native Regressionen und kompletter UI-Durchlauf einschließlich Speichern/Laden und LAN prüfen.
- [ ] Unabhängiger Review, Windows-Paket, sichtbare Paketabnahme und finale Messung.

Root besitzt Engine-/Blender-/Paketläufe und die Session-/Integrationsdateien.
Domain-Agent besitzt neue PaxSim-Kampagnendateien und portable Tests; UI-Agent
besitzt neue Shell-/Screen-Dateien; Asset-Agent besitzt nach Abstimmung visuelle
Erweiterungen. Keine gemeinsamen Dateien ohne Hand-off ändern.
