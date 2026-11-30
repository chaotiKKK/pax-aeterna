# Abnahme von Sprungplanung, Bergung und KI-Auftakt

Entwicklungsstand von Pax Aeterna auf Windows mit Unreal Engine 5.8.3. Zu diesem Stand gehören ein neues Kampagnenprofil für die Bergung und ein unveränderter Wiedergabepfad für Kampagnen im Format 6. Die veröffentlichte Ausgabe bleibt 0.6.3.

## Bedienung

- Im Flottenkommando übernehmen Zielwahl und Vorschau die aktuelle Schiffsauswahl. Die Vorschau zeigt die Ankunft des letzten Schiffs, den gesamten Treibstoffbedarf, die kleinste verbleibende Reserve und die Versorgung am Ziel. Die bestätigte Fahrt verwendet den Bewegungsbefehl der Karte. [Aufnahme der Sprungplanung](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/FleetPlanner-final.png>)
- Bei den Startzielen führt ein bekanntes Bergungssignal zur Systemkarte. Nach Ankunft eines einsatzbereiten Schiffs kann der Spieler 100 Energie, 70 Legierungen und 20 Einfluss sichern oder für drei simulierte Minuten 20 zusätzliche Forschungspunkte pro Minute erhalten. Bei zwei Forschungsbergungen verlängert sich der Bonus. Der Forschungsbildschirm zeigt die verbleibende Dauer. [Aufnahme der Bergungsentscheidung](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/Salvage-final.png>)
- Der Flotteninspektor lässt mehrzeiligen Hinweisen Platz und fasst gleiche Kolonisierungssperren zusammen. Beschriftungen der Systemkarte verwenden den Hintergrund des gewählten Designs mit lesbaren Farben für die Planetentypen.

## Spieltests

- Unreal meldete 203 bestandene Tests, davon zwei mit Warnungen. Die portablen MSVC-Tests meldeten 13 von 13. Darunter waren der reguläre Kampagnenstart aller drei Völker, die native Sprungvorschau, die Forschungsbergung und die Abweisung eines zweiten Anspruchs. [Unreal-Bericht](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/layout-native/index.json>) · [Portabler Bericht](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/portable-tests.log>)
- Im Windows-LAN-Lauf flog der Gast mit einem eigenen Schiff zum Signal. Die Simulation vergütete die Bergung einmal. Der Host wies den zweiten Befehl ab. Die beiden Peers teilten bei Auszahlung, Wiederholungsversuch und Wiederherstellung dieselben Tick- und Hash-Werte. [Host nach Laden](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/layout-lan/Host.salvage_restored.json>) · [Abgewiesener Gastbefehl](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/layout-lan/Client.salvage_rejected.json>)
- Der vollständige Seed-42-Durchlauf im Format 6 endete nach 29 Befehlen und 3279 Ticks mit Sieg und bestätigtem Save/Load. Der erwartete Zustands-Hash `3176892401561304136` blieb gleich. [Wiedergabenachweis](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/legacy-full-campaign-final.json>)

### Erste KI-Gefechte bei Seed 42

Bei einer früh postierten Patrouille wartet die KI im Anflugsystem auf die reguläre Gefechtserkennung, sobald dort ein lebendes und anwesendes Feindschiff steht. Die Tests vergleichen diese Patrouille mit der Orbitalverteidigung der Heimatwelt. [Simulationsszenarien](<F:/PaxAeterna/Tools/cmake/PaxCampaignTest/AiOpeningTests.cpp>)

| Startvolk | Erstes KI-Kampfschiff | Erstkontakt bei Orbitalverteidigung | Erstkontakt mit Patrouille |
| --- | ---: | ---: | ---: |
| Terranisch | 01:36,25 | 20:10,25 | 20:05,00 |
| Organisch | 01:20,00 | 20:15,25 | 20:05,25 |
| Kristallin | 01:17,50 | 20:09,75 | 20:04,75 |

## Bildzeiten auf Windows

Zwei Messläufe mit `Pax.Campaign.PlanetClose.v1` liefen jeweils 30 Sekunden bei 1920 × 1080 mit gleicher Szene, Profil und Simulationszustand wie die Referenz. P95 bezeichnet die Bildzeit, unter der 95 Prozent der Messwerte liegen. [Messprotokoll](<F:/PaxAeterna/Saved/QualityUpgrade/navigation-salvage-20261125/planet-close-final-runner.log>)

| Lauf | Referenz P95 | Entwicklungsstand P95 | Abweichung |
| --- | ---: | ---: | ---: |
| 1 | 4,920 ms | 4,952 ms | +0,65 % |
| 2 | 4,839 ms | 4,918 ms | +1,63 % |

## Offene Abnahme

Windows meldete ein aktives Display. Alle neuen Aufnahmen entstanden ohne sichtbares Windows-Fenster. Über ADB war kein physisches Android-Gerät verfügbar. Start auf ARM64, Hardware-GPU, Touch und Mehrspielerbetrieb über echtes WLAN stehen aus. Die Release-Tools prüfen inzwischen Format 7 und die fünf Bergungsquittungen für ein künftiges Windows–Android-Paar. Der Test mit genau diesem Paar steht noch aus. Mehrteilige Flottenrouten sind als eigener Mechanikpunkt offen.
