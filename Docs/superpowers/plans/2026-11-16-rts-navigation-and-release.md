# RTS-Steuerung und Systemdarstellung – Ergänzungsplan

Beauftragt am 16.11.2026: bestehende Kampagne vollständig abschließen, Flaggschiffdarstellung prüfen/korrigieren, Links-Auswahl mit Ziehrahmen, Rechts-Kontextbefehle, sichtbare Übergangsknoten und animierte Systemobjekte. Die ausdrückliche Umsetzungsgenehmigung gilt fort; keine erneute Freigabe erforderlich.

- [x] Flaggschiff: erster Capture und spätere Aufnahme im tatsächlichen UI vergleichen; Material-/Akzent- und Geometrieprüfung mit echtem Rendernachweis absichern.
- [x] Domain: lokale Navigation, Planetenziele, Angriff und atomare Gruppenbefehle; Tick-/Besitz-/Grenzvalidierung, Codec2 mit v1-Migration.
- [ ] Controller: LMB Einzel-/Shift-/Rahmenauswahl, RMB Kontext, Alt+RMB Orbit; keine Befehle durch UI-Panels/Modals; stabile Auswahl und Markierungen.
- [x] Systemdarstellung: beschriftete klickbare Nachbarsystemknoten, Orbit/Achse/Wolken/Korona anhand Spielzeit, Pause-/SaveLoad-stabil; Legacy unverändert.
- [ ] Native RED/GREEN, portable Tests, vollständige Pax-Suite und erneute echte LAN-Probe mit Gruppenbefehlen.
- [ ] Sichtbarer Spielablauf auf rechtem Monitor (x1920,y0): Setup, Forschung, Ausbau, Konfiguration, Bau/Refit, Gruppe, Kontextbewegung/Angriff, Gefecht, Pause, Save/Load.
- [ ] Finale vergleichbare Performance-Läufe; bei Messbefund begrenzt optimieren; Grenzen ausweisen.
- [ ] Windows Shipping Build/Cook/Stage/Archive, sichtbare Paketabnahme, eigenständiges ZIP/Starter/Hashes und aktualisierte Dokumentation.

Root führt alle Unreal-/Blender-/Paketprozesse seriell aus (Ausnahme kontrolliertes LAN-Prozesspaar), besitzt NetCommand/Subsystem/Wire und Preview/ShipVisualComponent. Domain-Agent besitzt FPaxCampaign und portable Tests; Input-Agent sämtliche PC-Dateien und Auswahl-HUD; Visual-Agent Map/Detail/CampaignVisuals/SystemNavigationActor. Keine gemeinsamen Mutationen ohne Übergabe. Alte Backups und fremde Prozesse bleiben erhalten. Keine Commits/Pushes.
