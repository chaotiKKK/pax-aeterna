# Astrolabium-Oberfläche, drei Schiffsstile und sichtbare Flotten

Der Nutzer hat am16.11.2026 den laufenden Forschungs- und Kampagnenauftrag um die gesamte Oberfläche, drei auswählbare Schiffsstile, eigene Forschungs-/Bedienassets, proportionierte Weltobjekte, Flottenhotkeys und sichtbare Gebäude erweitert. Diese Ergänzung ist Teil derselben freigegebenen Umsetzung. Skills: brainstorming, frontend-design, game-developer, unreal-cpp-gameplay, unreal-validation und lokale Asset-Produktion.

## Gestalterische Richtung

Eine sternkartografische Kommandobrücke mit Astrolabium-Motiv verbindet Titel, Navigation, Forschungsansicht und Flottensteuerung. Farbrollen: Obsidianblau `#07111F`, Stahl `#172B3D`, warmes Elfenbein `#E9E2CF`, Navigationscyan `#69D6E7`, Aktionsamber `#D5AC62`, Gegnerkoralle `#D47C76`. Überschriften, Lesetext und tabellarische Daten besitzen eine bewusste Typohierarchie mit lokal vorhandenen Schriften. Eigene Rahmenelemente und Zustände für Normal/Hover/Fokus/Gedrückt/Gesperrt ersetzen die grauen Standardknöpfe.

Der Titel erhält ein eigenes Weltraumpanorama mit klar getrenntem Menüblock. Im Spiel bleiben Ressourcen und Zeit kompakt oben, die Hauptnavigation links und der konkrete Kontext rechts. Die Kartenmitte bleibt frei; Flottenauswahl und Hotkeys stehen in einer unteren Leiste. Verwaltungsansichten nutzen denselben Rahmen mit klar lesbaren Arbeitsbereichen. Recherche, Listen und Details behalten ihren Fokus und ihre Scrollposition während des laufenden Simulationsfortschritts.

## Drei eigene Stilfamilien

- **Industrie:** kantige Panzerplatten, getrennte Triebwerksgondeln, sichtbare Struktur und technische Aufbauten.
- **Organisch:** fließende Rumpfschalen, Rippen, gewachsene Flügel-/Flossenformen und biolumineszente Details.
- **Kristallin:** prismatische Körper, kristalline Ausleger, schwebende Facetten und klare Lichtkanten.

Die Auswahl erfolgt beim Spielstart und wird im Kampagnenprofil gespeichert. Unterschiede beruhen auf eigener Geometrie und Silhouette. Drei Farbvarianten derselben Geometrie erfüllen den Auftrag nicht. Forschungs- und Gebäude-IDs behalten unabhängige stabile Assetzuordnungen. Blenderquellen, Export-/LOD-Budgets, Vorschaubilder und Hashes werden mitgeliefert.

## Maßstab und Ansichten

Die Darstellung unterscheidet strategische Symbole von nahen Systemobjekten. In der Übersicht erscheinen Flotten als zusammengehörige Formation mit Anzahl und Eigentümer. Im System sind Schiffe erkennbar kleiner als Planeten, Planeten kleiner als der Stern. Eine ausreichend große Auswahl-/Trefferfläche erhält die Bedienbarkeit, ohne die sichtbaren Schiffe künstlich planetengroß zu machen. Nahansichten/Konfigurator zeigen die Modelle im Detail. Umlauf-, Achsen-, Stations- und Orbitanimationen folgen der pausierbaren Spielzeit; reduzierter Effektumfang bleibt als Option möglich.

## Flotten und Verteidigungsorbits

`Ctrl+1` bis `Ctrl+9` ordnet die aktuelle Auswahl einer eigenen nummerierten Flotte zu. `1` bis `9` wählt die lebenden eigenen Mitglieder aus. Eine Neuzuordnung entfernt die Schiffe aus ihrer vorherigen nummerierten Flotte. Belegung, Taktik und Orbitauftrag werden autoritativ gespeichert und über LAN übertragen. Leere Slots, zerstörte Schiffe und abgewiesene Befehle haben klare, unverändernde Ergebnisse.

Flotten erhalten taktische Ausrichtung und gemeinsame Formationsabstände. Rechtsklick bleibt der Kontextauftrag für die aktuelle Auswahl. Die Planeten-/Flottenansicht bietet einen ausdrücklichen Verteidigungsorbit: Schiffe folgen dem bewegten Planeten mit Abstand und verteidigen dessen System. Die Galaxiekarte zeigt dabei die Flotte als Einheit, der Systemfokus bei Bedarf ihre Mitglieder. Kamera-/UI-Eingaben erzeugen keine unbeabsichtigten Weltbefehle.

## Sichtbarer Ausbau

Jeder der138 Gebäudeeinträge erhält eine eigene detaillierte Assetzuordnung. Fertiggestellte planetare Gebäude werden auf der Planetenoberfläche platziert; orbitale Bauten folgen einer Bahn am Planeten; Systembauten liegen in ihrer systemweiten Funktion im System. Laufende Bauaufträge erzeugen noch kein fertiges Gebäude. Abschluss, Zerstörung, Save/Load, Systemwechsel und Kampagnenwechsel synchronisieren sichtbare Instanzen aus dem tatsächlichen Zustand. Instanzen/LODs und gebündelte Änderungen begrenzen Kosten.

## Abnahme

Portable Tests prüfen Flottenzuordnung, Besitzer, Hotkeyslots, Formationen, Taktiken und Orbitaufträge. Native Tests prüfen echte Eingabemappings, sichtbare Auswahl-/Flottensymbole, alle Stilrezepte, Gebäude-Assetvollständigkeit, reale Bauabschlüsse und berechnete Proportionen. Die gesamte Oberfläche wird bei1920×1080 auf dem rechten Monitor geprüft. Danach folgen die erneuten Performance- und Shipping-Prüfungen des integrierten Stands.
