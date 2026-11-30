# Holografische Systemansicht – Umsetzung

**Ziel:** Die konkrete Nutzerreferenz als bedienbare native Systemansicht integrieren und zusammen mit dem laufenden Forschungs-/Flottenausbau ausliefern.

**Architektur:** Bestehende Campaign bleibt einzige Autorität. Neue Holo-Welt- und HUD-Klassen projizieren deren Daten; der Controller verbindet lokale Filter und Kamerawünsche. Legacy-Darstellung bleibt kompatibel.

**Technik:** Unreal 5.8 C++, UMG/Slate, Instanced Static Meshes, eigene bestehende Blender-Assets und zusätzliche begrenzte Materialgraphen.

**Spezifikation:** `Docs/superpowers/specs/2026-11-17-holographic-system-design.md`

- [ ] Root: Gesten- und Übergangstests schreiben, nativen RED beobachten, danach Kamera/RMB umsetzen und testen.
- [ ] code_audit: nativen Solarimportfehler anhand realer reflektierter Pins korrigieren, Root importiert; Solar-RED auf GREEN bringen. Danach Nachtlichter/Planetmaterialien prüfen.
- [ ] holo_world: isolierte neue Weltklasse samt Tests; Raster, Strahl, Pins, Datenbeschriftungen, Ringe und begrenztes Asteroidenband. Erst RED, dann GREEN.
- [ ] import_materials: laufende vier UI-Korrekturen eingefroren; neue Holo-System-HUD-Klasse samt Tests, kompakte Presets/Filter/Inspektor. Erst RED, dann GREEN.
- [ ] Root: Actor/HUD im Controller verbinden, Sichtbarkeit/Lebenszyklus/UI-Hitgrenzen und Kamera prüfen. Aktuellen Freebuff-Stand vor Release erneut prüfen.
- [ ] Root: vollständige native/portable/Python-Tests, sichtbare Flows rechts, Expanded-LAN und aktuelle reproduzierbare Performance-Szenarien abschließen.
- [ ] Root: Shipping-Paket erstellen, echtes Paket sichtbar und per LAN testen, ZIP mit Dateihashes verifizieren, Abnahmebericht und Bedienhinweise aktualisieren.

Keine Agenten starten selbst Unreal/Blender oder Builds. Alle Engineprozesse werden vor Start auf Besitz und ausreichenden freien Speicher geprüft. Keine externen Nachrichten, Commits oder Pushes.
