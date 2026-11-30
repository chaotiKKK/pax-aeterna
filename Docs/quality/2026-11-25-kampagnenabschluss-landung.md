# Kampagnenabschluss, Landung und Planetenprofil

25. November 2026

## 1. Ziel der Iteration

Eine Eroberung soll zu einem eindeutigen Kampagnenergebnis führen. Die planetare Landung soll sich direkt am Zielplaneten vorbereiten und auslösen lassen. Für die animierte Nahansicht soll eine wiederholbare Frametime-Messung vorliegen.

## 2. Ausgangslage

Der vorige Seed-42-Prüflauf konnte beide feindlichen Kolonien erobern und die gegnerische Flotte ausschalten. Die Partie blieb anschließend spielbar. Die direkte Einnahme war als Domänenbefehl verfügbar. Der Planeteninspektor bot bis dahin den Orbitalangriff an.

## 3. Testmatrix

| Bereich | Nachweis | Ergebnis |
| --- | --- | --- |
| Simulation | Portable MSVC-Suite und spezifische Landungsfälle | 10/10 Testziele, zusätzlich 7 Landungsproben |
| Windows | Unreal Development für Win64 | Build erfolgreich |
| Oberfläche | Unreal-Suite mit den neuen Tests für Abschluss und Landung | 199 bestanden, davon 2 mit Warnung |
| KI-Kampagne | Reguläre Befehle im Unreal-Spiel mit Seed 42 | Sieg nach 29 Befehlen und 3279 Ticks |
| Speicherung | Tatsächlichen Siegstand speichern und laden | Ergebnis, Tick und Zustands-Hash identisch |
| LAN | Lokale Host- und Client-Prozesse mit dem Siegstand | Sieg und Niederlage bei gleichem Tick und Hash. Server verweigert den späten Clientbefehl |
| Planetenansicht | Zwei Messfenster mit gleicher Spielszene und Kamera | P95 4,64 ms und 5,41 ms |

## 4. Prüfperspektiven

- Als Einsteiger sehe ich beim Kampagnenende einen klaren Ausgang und kann die Karte oder das Hauptmenü öffnen.
- Als Taktikspieler sehe ich Anflug, Belagerung, Landungsbereitschaft und Kosten im selben Planeteninspektor.
- Als Siedler kann ich mit einer lebenden Arche weiterkämpfen oder umsiedeln, auch nach dem Verlust der letzten Kolonie.
- Als LAN-Mitspieler erhalte ich das Ergebnis aus Sicht meines Reichs. Die Autorität sperrt Änderungen für beide Reiche.
- Für die Darstellung prüft ein reproduzierbarer Lauf die geöffnete Planetenansicht mit mitgeführter Kamera und sichtbaren Schiffen.

## 5. Priorität

Die Spieluhr und die Befehlsannahme enden am autoritativen Simulationsschritt. Der Endstand lässt sich laden, speichern und auf der Karte betrachten. Die Animation und die Oberfläche konnten dadurch mit denselben regulären Spielständen getestet werden.

## 6. Umsetzung

Sieg, Niederlage und Remis ergeben sich aus bewohnten Kolonien und lebenden Schiffen. Der erweiterte Kampagnenmodus behält das Speicher- und Snapshot-Format. Der Ergebnisdialog zeigt Kolonien und Schiffe und ist nach dem Schließen über die obere Leiste erneut erreichbar. Kartenbetrachtung und Kameraeingaben bleiben in der abgeschlossenen Partie verfügbar.

Die direkte Landung verlangt einen Truppentransporter im Zielorbit. Ihre Voraussetzungen werden für die aktuelle Schiffsauswahl ausgewertet. Verdeckte Verteidigungswerte bleiben im Inspektor verborgen. Eine erfolgreiche Einnahme räumt die erledigte Belagerungsorder am Zielplaneten sofort auf.

## 7. Verifikation und Messdaten

Der KI-Prüflauf verwendete Schirm, Halten und Durchbruch und öffnete Forschung, Werft, Kampf und Gefechtsbericht. Nach 819,75 Sekunden Simulationszeit waren zwei gegnerische Kolonien erobert. Zwei eigene Schiffe überlebten und beide gegnerischen Bestände waren ausgeschaltet. Der aktuelle Hash lautet `3176892401561304136`. Der geänderte Hash gegenüber dem vorigen Bericht lässt sich auf das bereinigte Belagerungsflag und die Prüfsumme zurückführen.

| Durchlauf in der Planeten-Nahansicht | Frames | P50 | P95 | P99 | Ø Engine-FPS |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 7129 | 4,19 ms | 4,64 ms | 4,92 ms | 237,6 |
| 2 | 6849 | 4,25 ms | 5,41 ms | 6,16 ms | 228,3 |

Beide Läufe nutzten den Windows-Entwicklungsbuild bei 1920 × 1080 mit RTX 5070 Laptop GPU, Seed 42, Sol 2 und taktischer Projektion. Der Warmlauf von 10 Sekunden lag jeweils komplett vor dem 30-Sekunden-Messfenster. Position, Abstand und Ausrichtung der Kamera sowie der Ausgangszustand waren identisch. Die Werte messen Engine-Frameintervalle ohne Displayausgabe.

- [Windows-Build](../../Saved/QualityUpgrade/campaign-end-20261125/build-verified.log)
- [Unreal-Testbericht](../../Saved/QualityUpgrade/campaign-end-20261125/native-suite/index.json)
- [KI-Partie](../../Saved/QualityUpgrade/campaign-end-20261125/campaign-sieg.json) und [gerenderter Siegdialog](../../Saved/QualityUpgrade/campaign-end-20261125/campaign-sieg.png)
- [LAN-Ergebnis des Hosts](../../Saved/QualityUpgrade/campaign-end-20261125/lan-terminal/Host.terminal_verified.json) und [abgewiesener Clientbefehl](../../Saved/QualityUpgrade/campaign-end-20261125/lan-terminal/Client.terminal_rejected.json)
- [Planetenprofil 1](../../Saved/QualityUpgrade/campaign-end-20261125/planet-close/run-1.json) und [Planetenprofil 2](../../Saved/QualityUpgrade/campaign-end-20261125/planet-close/run-2.json)

## 8. Abnahmegrenzen

Die Unreal-Suite meldete Warnungen in `Pax.Campaign.Input.FleetHotkeys.Lifecycle` und `Pax.Session.Facade`. Beide Tests bestanden. Windows erkannte einen einzelnen Monitor. Die Renderprüfungen liefen ohne sichtbares Fenster. Der LAN-Test nutzte zwei Prozesse am selben Rechner. Es war kein natives Android-Gerät verbunden.

Die Planetenmessung ist eine Referenz für künftige Vergleiche. In der Nahaufnahme von Sol 2 ist an einer zweiten Ozeanwelt noch dieselbe Kontinenttextur sichtbar.

## 9. Weiterer Prüfstand

Für den gepaarten Release sind die Abnahme auf einem ARM64-Gerät und der Multiplayer-Test über ein physisches Netzwerk offen. Der reproduzierbare Planetenlauf kann nach Änderungen an Ozeanwelt-Varianten erneut als Vergleich ausgeführt werden.
