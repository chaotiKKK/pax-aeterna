# Modern Pax Quality – freigegebener erster Ausbau

## Freigabe und Ziel
Am 16.11.2026 hat der Nutzer den ersten Ausbau aus `C:/Users/HP/Documents/ChatGPT/pax/audit/2026-11-16/AAA-Analyse-und-Ausbauvorschlag.md` vollständig zur Umsetzung und Prüfung freigegeben. Zusätzliche Richtung: möglichst nah am ursprünglichen Pax Imperia, modern umgesetzt. Weitere Freigabe desselben Umfangs ist nicht erforderlich.

Ein durchgehender Abschnitt verbindet Galaxiekarte, Sonnensystem, zwei Schiffsklassen und eine abgeschlossene Gefechtsrunde. Die klare Hierarchie Galaxie → System → Planet, ein dunkler ruhiger Hintergrund, lesbare Flotten und zurückhaltende technische UI sind die Bezugspunkte. Eigenständig erzeugte Modelle/Texturen; keine Originaldateien werden benötigt.

## Umfang und Grenzen
- Windows 1080p als erste Referenz, Unreal 5.8.3, Blender 5.2.1 LTS.
- Korvette/Kreuzer, Fels-/Ozean-/Gasplanet, eine ausgearbeitete Nahansicht; bestehende Station/Ark bleiben kompatibel.
- Kamera/Touch/Auswahl, richtige Detailwechsel, eine gemeinsame Szenenerzeugung, korrekte Belichtung und Shader.
- Dieselben Assets in Spiel/LookDev/Gefecht, begrenzte VFX, Geschwindigkeit/Skip/Ergebnis/Rückkehr zur Karte.
- Sicherer Staging-Import mit nachgewiesenem Fehlerfall ohne Verlust kanonischer Assets.
- Editor-/Simulations-/Integrationstests, neue visuelle Nachweise, reproduzierbare Performance-Messung und gepackter Windows-Build.
- Android bleibt unterstützt; kein ungeprüftes Geräteergebnis behaupten. Vollständiger LAN-Transport und komplette Wirtschaftsüberarbeitung bleiben eigene spätere Meilensteine.

## Verträge
- PaxSim bleibt enginefrei; aktuelle Hull-IDs und separate Schildverrechnung sind maßgeblich. Veraltete CMake-Erwartungen werden berichtigt und um aussagekräftige Gefechtsregressionen ergänzt.
- Szenenerzeugung wird wiederverwendet. Eingaben aktualisieren die sichtbare Camera-Komponente; Distanz/Detailwahl verwenden deren Weltposition.
- Asset-Bibliothek bleibt gemeinsame Pfadquelle. Pflichtassets dürfen nicht still als Engine-Kugeln abgenommen werden.
- Schiff LOD2 maximal 5.000 Dreiecke, drei LODs, UVs und Akzentmasken; Materialsektionen 1–2. Gemeinsame 2k-PBR-Oberflächen und Mipmaps.
- Physikalische Belichtung und Belichtungskorrektur werden getrennt; Standardprofil liefert lesbare Rümpfe ohne ausgebrannte Flächen.
- Import prüft alle Quellen vor dem ersten Schreiben, validiert Staging-Meshes/LODs/Materialien, sichert den Altstand und ersetzt erst danach kanonische Assets. Jeder Fehler erzeugt einen Fehlschlagstatus.
- VFX verwenden konsistente lokale Koordinaten und zeitlich begrenzte Pool-Einträge.

## Abnahme
Benannte Regressionen für Kameraeingabe, Systemwechsel, einmaligen Szenenaufbau, Pflichtassets/LODs, Shader, VFX-Endzustand und Battle-Rückkehr. Blender-Manifest mit tatsächlichen Dreieckzahlen, Materialslots, Bounds/UVs und Quelldateien. Import-Fehlerfall mit unveränderten kanonischen Assets. Captures von Karte/System/Gefecht/Nahansicht werden angesehen. Gleicher Seed/Kamera/Workload bei Performance-Vergleichen; Aufwärmphase und drei 60-Sekunden-Messungen; CPU/GPU/Framezeiten und Grenzen dokumentieren. Ziel 60 fps bei 1080p auf RTX 5070 Laptop GPU, mit festgehaltenem Profil. Gepackten Build starten und den Abschnitt prüfen. Visuelle Bedienung ausschließlich auf dem rechten physischen Monitor.

## Wiederherstellung
Der saubere Ausgangsstand fd89527 ist vor Änderungen unter `Saved/Backups/2026-11-16-upgrade-baseline/tracked-fd89527.zip` archiviert. Kein Löschen fremder Daten, kein Push und keine ungefragten Commits.
