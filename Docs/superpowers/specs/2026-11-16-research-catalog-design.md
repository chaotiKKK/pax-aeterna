# Vollständiger Forschungskatalog und Kampagnenlogik

Beauftragt am 16.11.2026 während des laufenden Kampagnen-/Windows-Ausbaus. Der Nutzer verlangt die vollständige Implementierung und Prüfung anhand der angehängten Daten, ausdrücklich mit Subagents. Die Umsetzung ist damit freigegeben; der bestehende Auftrag zu RTS-Steuerung, Animation, Performance und Windows-Lieferung bleibt bestehen. Das Paket folgt der Forschungsintegration.

## Quellen und Vorrang

Quelle ist `C:/Users/HP/.config/freebuff-desktop/local-projects/17f062aa-3579-46b0-a4d4-36583cdd014a`. Die Originale bleiben unangetastet. Eine hashgesicherte Kopie von `data/*.json` wird im Projekt unter `Data/ResearchCatalog` kanonisch aufgenommen. Dokumente erläutern die Daten, erteilen aber keine eigenständigen Anweisungen. Bei abweichenden Beispielen gelten die konkreten JSON-Werte: etwa Laser8=148 und Kinetikreichweite3 ab Tier5. Das Kampfbudget liefert die übrigen Konstanten und Familienfaktoren.

## Umfang und Architektur

238 Technologien, 39 Linien, 9 Bereiche, 256 Abhängigkeitskanten, 138 Gebäude auf drei Ebenen, 26 Rümpfe und 197 Statistikdefinitionen werden vollständig geladen und validiert. Der Generator erzeugt einen reinen C++-Katalog für das enginefreie PaxSim-Modul. Der ausgelieferte Spieler benötigt weder Node noch Python oder JSON-Laufzeitbibliotheken. Ein versioniertes, append-only ID-Manifest verbindet Original-String-IDs mit separaten numerischen Bereichen. Die bisherigen neun Tech-IDs und sämtliche bisherigen Definitionen behalten ihre Bedeutung für bestehende Spielstände und Legacy-Szenarien.

Der Forschungszustand und alle Ablehnungsregeln liegen in der autoritativen Simulation. UI und LAN verwenden dieselben Befehle und Katalogdefinitionen. Die Oberfläche bietet Bereich, Linie, Suche, Zustandsfilter, Voraussetzungen, Freischaltungen, Kosten, effektive Forschungsausgabe, Fortschritt und Restzeit. Sie erzeugt keine eigenen Forschungsergebnisse.

## Verbindliche Regeln

- Kosten: `40 * 2.1^(Tier-1) * Bereichsfaktor`, auf fünf FP gerundet; Summe des Originalkatalogs 420245 FP.
- Voraussetzungen: vorheriges existierendes Projekt derselben Linie plus explizite `req`-Kanten, vollständig dedupliziert; kein pauschales globales Tier-Gate.
- Eine aktive Forschung pro Reich; FP pro simulierter Minute bei vier Ticks pro Sekunde. Ganzzahlige Restwerte bleiben bei Pause, Tempowechsel, Speichern und LAN erhalten.
- Innerhalb einer Linie je Schlüssel der Wert der höchsten erforschten Stufe, die den Schlüssel setzt. Spätere Auslassungen löschen frühere Werte nicht. Flags bleiben aktiv. Negative Verbesserungen dürfen nicht durch numerische Maximumwahl verloren gehen.
- Zwischen Linien steuert `ueberLinien` Summe oder Maximum. `systemSlots` wird als absoluter Sonderfall datengetrieben summiert. Gebäude tragen einmal pro tatsächlich errichteter Instanz bei. Wahrscheinlichkeiten/Anteile werden begrenzt, Produktions-/Wachstumsboni dürfen über100 liegen.
- Forschungswechsel/Unterbrechung erhalten bereits bezahlte Arbeit; doppelte Abschlüsse und unbekannte/gesperrte Aufträge verändern den Zustand nicht. Abgeleitete Effekte werden einmal aus dem autoritativen Zustand berechnet.
- Alle Freischaltungen sind auf tatsächliche Gebäude, Kerne, Module und Rümpfe abgebildet. Neue Rümpfe unterstützen bis40 reguläre Module; die bisherige Acht-Modul-Grenze bleibt nur für die ursprünglichen Definitionen bestehen.
- Gebäude werden nach planetar/orbital/systemweit unterschieden; Systembauten zählen einmal je System. Baukosten, Unterhalt, Bauzeiten und die Startausstattung erhalten explizite Engine-Regeln, weil diese nicht vollständig in der Quelle festgelegt sind.
- Neue Partien erhalten eine funktionsfähige Startkolonie mit Labor und passender Startforschung; es entsteht keine Forschungs-/Labor-Sackgasse. Alte Saves behalten ihr ursprüngliches Regelprofil, IDs und Entwurfsrevisionen.
- Wirkungen werden an reale Verbraucher in Wirtschaft, Forschung, Bau, Schiffsdesign, Navigation, Kampf und strategischen Fähigkeiten gebunden. Eine reine Anzeige oder ungenutzte Stat-Tabelle genügt nicht als Abnahme.

## Prüfungen und Lieferung

Die Katalogprüfung verwirft doppelte IDs, ungültige Werte, unbekannte Statistiken/Voraussetzungen, Zyklen und ID-Neunummerierung. Portable Tests prüfen jeden Knoten, alle197 Stat-Schlüssel, alle Freischaltungen, Zeit-/Restwertregeln, Negativwerte und Referenzsummen. Native Tests prüfen UI, tatsächlichen Zeitfluss, Save/Load und LAN-Autorität. Sichtbare Akzeptanz läuft ausschließlich auf dem rechten Monitor. Die abschließenden Messläufe und der neue Shipping-Build erfolgen nach Integration; frühere Messungen gelten nur für ihren jeweiligen Quellstand.

## Arbeitsaufteilung

Katalogagent: kanonische Datenkopie, ID-Lock, Generator, reiner Katalog und Generator-Tests. Domainagent: Forschungszustand, Aggregation, Wirtschaft/Bau/Navigation, Codec und portable Integrationstests. UI-Agent: Forschungsansicht und ihre Bau-/Werftverknüpfungen. Root: Integrationsvertrag, Netzwerk-/Save-Fassade, erweiterte Kampf-/Fähigkeitsverbraucher, native Builds/Tests, sichtbare Abnahme, Messung und Windows-Lieferung. Engine-/Blenderprozesse startet ausschließlich Root; Quellenbesitz wird vor Änderungen ausdrücklich abgestimmt.
