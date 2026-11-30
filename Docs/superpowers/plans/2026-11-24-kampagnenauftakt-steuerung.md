# Kampagnenauftakt, Forschung und Kartensteuerung

Die Galaxiekarte bleibt der Ausgangspunkt. Drei freiwillige Ziele auf der Karte führen zu einer vorhandenen Kolonisierungsmöglichkeit, zu einer konkreten Forschung mit Freischaltung und zur Werft. Sie zeigen den tatsächlichen Spielstand. Das ist der vom Spieler ausgewählte Ausbau der [Projektnotizen](C:/Users/HP/Documents/ChatGPT/pax/findings.md).

- [x] Forschungsprofil in PaxSim versionieren und durch Forschungskosten, Echtzeitfortschritt sowie einen Ladevergleich prüfen. Vierfache Forschungsausgabe in neuen Partien schließt eine 45-FP-Technik bei 10 Basis-FP/min in rund 68 Sekunden ab. Der Zeitfaktor der übrigen Simulation ist davon unabhängig.
- [x] Freiwillige Startziele auf der Galaxiekarte mit Sprüngen zu Planet, Forschung und Werft. Der Spielstand speichert die tatsächlich erreichten Ziele.
- [x] Eigene ungruppierte Schiffe in der Galaxie einzeln darstellen. Auswahl, Auswahlrahmen und Rechtsklickaufträge verwenden die bestehenden Autoritätsprüfungen. Rechtsklick wählt in der Galaxie ein Zielsystem und im System einen freien Punkt oder ein Objekt.
- [x] Planetare Belagerung durch einen Echtzeitbefehl. Das Schiff fliegt ins Zielsystem und in den Orbit. Beschuss baut Verteidigung ab, eine ausgerüstete Invasionsflotte kann danach landen. Eskorte, Ressourcen und Kriegslage fließen in die Prüfung ein.
- [x] Durchgängiger portabler Kampagnentest für alle drei Rassen. Alle zehn portablen Tests sind bestanden.
- [x] Engine-Build, native Tests, Aufnahmen und Windows-Paket. 186 Unreal-Tests und zehn portable Tests bestanden. Der Unreal-Lauf meldet drei Warnungen zu einem HTTP-Zeitlimit, reserviertem RHI-Adressraum und einem absichtlich ungültigen Testgebäude.
- [ ] Sichtbare Abnahme auf dem rechten Monitor, sobald Windows ihn als eigenen Bildschirm meldet.

## Windows-Testpaket 0.6.0

Das fertige ZIP liegt unter `F:/PaxAeterna/Releases/PaxAeterna_0_6_0_Windows_Test_20261124_r2.zip`. Die Dateiliste und die Prüfsummen aller 35 ZIP-Dateien stimmen mit dem Paket überein. Start über `PaxAeterna.exe` aus dem ausgelieferten Ordner mit Standardkarte, Logo und Titel erfolgreich. Die Hinweise zu Modellen und Audiolizenzen liegen im Paket.

Die Aufnahmen aus dem gepackten Spiel zeigen Titel, Galaxie, taktisches System, maßstäbliches System, Planet, Forschung und Werft. Bei neuen Anzeigeeinstellungen startet das System taktisch. Die maßstäbliche Ansicht bleibt als wählbare Perspektive vorhanden. Für beide Ansichten gilt dasselbe Simulationsmodell.

Der 30-Sekunden-Benchmark des ruhigen Heimatsystems bei 1920 × 1080 erfasste 7.981 Frames. Die mittlere Bildrate betrug 266,04 FPS. Das 95. Perzentil der Frametime lag bei 4,20 ms. Nachweise liegen unter `F:/PaxAeterna/Saved/QualityUpgrade/opening-20261124/shipping-v2`. Windows meldete bei der abschließenden Prüfung ein aktives Display.
