# Kompakte Oberfläche und physikalische Sternsysteme

Der Nutzer hat die kreative Umsetzung und das abschließende Windows-Paket bereits ausdrücklich beauftragt. Der korrigierte Studioname ist exakt **SeBBos chaotiKKK Game Studio**. Dieser Ausbau ersetzt die vorherige Designabnahme; deren Paket und Messungen bleiben historische Nachweise.

## Oberfläche

Zwei persistente Designs mit gemeinsamer kompakter Geometrie: Flottenkonsole (Graphit/Cyan) und Imperiale Kartografie (Marineblau/Elfenbein/Messing). Ressourcen-/Zeitzeile etwa40px, Navigation48px, ausklappbarer Kontextinspektor300px, neun Gruppenchips40x32px. Bei1280x720 kleinere Navigation und Reflow statt abgeschnittener fester Spalten. Forschungssuche/Filter, Werftentwurf, Auswahl und Pause beim Themewechsel erhalten. Tatsächliche Controls blockieren Weltklicks; die freie Kartenmitte bleibt bedienbar.

Normaler Programmstart zeigt einmal einen überspringbaren dreisekündigen Studioauftakt. Skip-Ereignis wird verbraucht. Titelansicht ist eine vollflächige echte 3D-Szene mit eigenem Planet, Atmosphäre, Wolken und bewegter Station, überlagert von flachen Menüaktionen. Sichtbarer Text außer Aktionen nur Spieltitel, exakter Studioname und konfigurierte Version0.4.0. Kein Werbetext und kein letterboxartiges Hintergrundbild. Dieselbe World-Kamera statt permanentem zweitem SceneCapture. Präsentationsuhr unabhängig von Kampagne; im Spiel verborgen und Tick deaktiviert. Reduzierte Menübewegung als Option.

## Simulation und Darstellung

Neue UI-Partien setzen explizit PhysicalWorldVersion1. Bestehende API-Fixtures/Benchmarks bleiben standardmäßig Version0. Physical1 speichert quantisierte physische Stern-/Planeten-/Bahnparameter,4–8Planeten jeSystem, maximal256. Kepler-Zweikörperbahnen mit gemeinsamer ausgewiesener astronomischer Zeitraffung; Pause stoppt sie. Keine Behauptung einer N-Körper-Simulation oder realer FTL-Antriebe.

HZ-Modell1 folgt NASA Exoplanet Archive POE: optimistische Grenzen recentVenus0.75AU und earlyMars1.77AU bei Sonnenleuchtkraft, jeweils sqrt(L/Lsun)-Skalierung. Leuchtkraft konsistent mit Radius/effektiver Temperatur. Quelle: https://exoplanetarchive.ipac.caltech.edu/docs/poet_calculations.html . HZ ist eine Modellzone, keine bewiesene Bewohnbarkeit fiktiver Rassen.

Physikalische AU werden gleichmäßig auf persistente Navigationskoordinaten abgebildet. Ansicht verändert niemals Domainkoordinaten. Gemeinsame Projektion für Welt, Eingabe, Orbits, HZ, Gebäude, Flotten, Knoten und Kamera. Maßstäbliche Ansicht benutzt denselben Faktor für Radien und Entfernungen; winzige Körper erhalten getrennte Symbole. Taktische Übersicht ist als größenangepasst gekennzeichnet und invertierbar. Systemdetail bleibt expliziter Kontext unabhängig von Kameraentfernung. Fremdsystemschiffe werden lokal nicht dargestellt.

Frische Einstellungen starten maßstäblich:1AU=100000UEcm. Sonne hat465cm Radius, Erde4.26cm. Planetenkamera setzt Mindestdistanz50cm und tatsächlichenRadius*12 ein; so bleibt ein Erdfokus vor NearClip10cm sichtbar. Gesamtsystemkamera, Raylänge und Grenzen wachsen aus dem Systemradius. Taktische Übersicht ist eine bewusst wählbare Alternative. Standardzeitraffung0.01astronomischeTage/Simsekunde (24hRotation100s).

Rassen erhalten dieselbe Verteilung und gleichwertige Heimat-/frühe Kolonisationspakete; keine erfundene Biologie als ursprüngliche Katalogdefinition ausgeben. Vorhandene Forschungs-/Kampfboni bleiben. Physikalischer Körpertyp und spielerische Kolonisierbarkeit werden bewusst unterschieden.

## Kompatibilität und Abnahme

Physical1 nutzt Format4/Rules2; alte Formate1/2/3 Rules1 bleiben unter ursprünglichem Modell fortsetzbar und kanonisch wie zuvor. Alte Welten nicht ausSeed neu erzeugen. Save-/Netzumschlag und2MiB-Limit unverändert, maximaleWelt gezielt testen. Testnamen/Messszenarien unterscheiden Legacy und Physical.

Root allein startet Unreal/Blender/Builds. Sichtbare Tests ausschließlich auf rechtem physischen Monitor. Original-Freebuff-Daten bleiben read-only und werden vor Paket erneut auf Drift geprüft. Keine Commits/Pushes oder kostenpflichtigen Dienste. Native Regression, portable Domain-/Pythonprüfungen, tatsächliches Shipping-Asset-/LAN-/Performance-/UI-Testing und verifiziertes Windows-ZIP folgen nach Integration.
