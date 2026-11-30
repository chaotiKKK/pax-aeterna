# Forschungskatalog – Implementierungsplan

**Ziel:** Den gelieferten Katalog vollständig und autoritativ in Pax Aeterna nutzbar machen und gemeinsam mit dem bereits beauftragten Ausbau ausliefern.

**Architektur:** Validierte JSON-Quelle → stabiler C++-Katalog → deterministische Kampagnenregeln → gemeinsame UI/LAN-Befehle. Legacy-Definitionen und alte Spielstände bleiben separat lesbar.

**Tech Stack:** Unreal5.8 C++, enginefreies PaxSim, Python-Kataloggenerator und portable/native Tests.

**Spec:** `Docs/superpowers/specs/2026-11-16-research-catalog-design.md`

## Globale Vorgaben

Keine Änderungen an den angehängten Originalen, keine bezahlten Provider, keine fremden Prozesse beenden, kein Commit/Push. Sichtbare Tests nur auf dem rechten Monitor. Neue Engineprozesse erst nach Prozess-/Speicherprüfung. Bereits bestehende91 native und26 Python-Prüfungen erhalten.

- [ ] Kanonische Daten übernehmen, Hashes/ID-Lock erzeugen, Validator mit fehlerhaften Fixtures zuerst rot prüfen; C++-Katalog und Lookups vollständig generieren.
- [ ] Öffentlichen Katalog-/Domain-/UI-Vertrag festschreiben; getrennte IDs, neue Save-Version, v1/v2-Migration und Legacy-Regelprofil festlegen.
- [ ] Forschungsbefehle/Wechsel/Pause, FP-pro-Minute-Restwerte, Linienaggregation und197 Statdefinitionen mit Referenztests integrieren.
- [ ] 138 Bauangebote und26 Rümpfe, Kerne und erforschte Module an reale Gate-/Kosten-/Slot-/Energieprüfungen anbinden; bestehende Definitionen unverändert erhalten.
- [ ] Wirtschaft, Bauleistung, Navigation, Kampf und strategische Fähigkeiten mit überprüfbarer Effektzuordnung ausstatten; AI nutzt den neuen Forschungs-/Entwurfspfad.
- [ ] Forschungsansicht mit Bereich/Linie/Suche/Status und klaren Details aufbauen; lange Listen begrenzt aktualisieren und effektive Regeln aus der Domain beziehen.
- [ ] Codec/Wire/Save-Fassade und sichtbare Schiffsrezepte für neue IDs/40Slots integrieren; alle alten und neuen portablen/nativen Prüfungen ausführen.
- [ ] Sichtbare Abnahme rechts: neuePartie→Forschung→Gebäude/Werft→Entwurf/Bau/Refit→Bewegung/Kampf→Save/Load, außerdem voller LAN-Transport.
- [ ] Finale Szenarien messen, bei konkretem Befund begrenzt optimieren, Shipping cooken/stagen, das Paket selbst prüfen und ein SHA-verifiziertes Windows-ZIP erstellen.

Jede Implementierungsgruppe behält einen aussagekräftigen RED/GREEN-Nachweis; Root führt Builds erst nach frozen-Meldung der betroffenen Quelleneigner aus. Das Ergebnis wird nicht vorzeitig als vollständige Abnahme bezeichnet.
