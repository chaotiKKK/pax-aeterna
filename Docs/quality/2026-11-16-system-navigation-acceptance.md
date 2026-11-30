# Systemnavigation und lebende Systemansicht

Stand: 16.11.2026. Dieser Abschnitt dokumentiert die lokale Darstellung; die Simulation bleibt die einzige Autorität für Befehle, Positionen und Zeit.

Im fokussierten Kampagnensystem entstehen auswählbare Übergangsknoten ausschließlich für `GetNeighborSystemIds`, das den Routengraphen von `FGalaxyGenerator` verwendet. Jeder Knoten trägt Zielname und Himmelsrichtung. Die Buttons liegen 5700 Welt-cm vom Sternzentrum entfernt und blockieren nur Auswahlrays. Umrandungen, Richtungspfeile, Texte, Umlaufbahnen, Asteroiden, Station und Auswahlmarker haben keine Kollision. Der Legacy-Detailpfad behält nicht blockierende Planeten. Beim Verlassen des Fokus, Austausch der Kampagne oder Verbergen der Karte werden alte Detail-/Navigationsakteure entfernt.

`APaxGalaxyMapActor` liefert `GetFocusedSystemId`, `GetLinkedSystemForComponent` und `GetPlanetPosition`. `APaxCampaignVisualsActor` liefert Weltposition und vollständige Assemblygrenzen jedes sichtbaren Schiffes, `SetSelectedShips` und die tatsächliche Zielposition. Die Eingabe kann dadurch dieselben sichtbaren Meshes anklicken und für die Rahmenauswahl projizieren. Auswahl-IDs werden dedupliziert, auf eigene lebende Schiffe begrenzt und bei unveränderten IDs ohne erneute Auswahlmutation übernommen.

Planetpositionen stammen unmittelbar aus `FPaxCampaign::GetPlanetLocalPosition`, Schiffpositionen aus `GetShipLocalPosition`, jeweils einschließlich des Uhrrests. Achsenrotationen mit fester Neigung, differenziell rotierende Wolken, Korona, Stationsrotation und Asteroidengürtel verwenden ausschließlich `Tick * TickSeconds + ClockRemainder`. Der Wolkenshader erhält `Speed=0`; seine Textur gleitet nicht über unabhängige Shader-Walltime weiter. Eine identische Kampagnenzeit erzeugt dieselbe Pose nach Pause und Laden. Der Renderer schreibt keine Simulationsfelder.

Die Detailansicht ergänzt eine vorhandene Station, zwölf vorhandene Asteroiden in drei ISMs, 18 Koronastrahlen in einem ISM und ein schattenloses lokales Sternlicht. Übergänge benötigen pro Nachbar einen klickbaren Würfel, ein Textlabel und acht gemeinsam instanzierte Führungssegmente. Auswahl und tatsächliche Befehlsziele sind auf 64 Schiffe begrenzt: zwei ISMs mit maximal 1536 Auswahlsegmenten und 1280 Ziel-/Pfadsegmenten. Diese Grenzen stammen aus der Implementierung; sie sind kein GPU-Leistungsnachweis.

Der koordinierende Agent hat die beiden neuen Tests zuerst gegen den bisherigen Renderer ausgeführt: fehlende Übergänge und statische Umlaufpositionen schlugen erwartungsgemäß fehl. Der anschließende integrierte Editorbuild `Saved/QualityUpgrade/tests-green/rts-integration-build-v1.log` kompilierte die neuen Produktions- und Testdateien und endete erfolgreich. Im frischen `rts-full-v1.log` bestanden:

- `Pax.Campaign.Navigation.VisibleGraphNeighbors`: Nachbaranzahl, Beschriftung, stabile Hit-Zuordnung, tatsächliche Visibility-Rays und Fokusabbau.
- `Pax.Campaign.Navigation.DeterministicSystemMotion`: sichtbarer Orbitfortschritt, unveränderte Domain durch Rendering, Pause und identische Pose nach isoliertem Save/Load.
- `Pax.Campaign.Navigation.ActualOrderProjection`: echte lokale Navigation, Weltposition/Assemblygrenzen, eigene deduplizierte Auswahl, echte Zielmarker, Bewegung und Pause.

Die Sichtprüfung von Panel-Freifläche, Knotentexten und ruhiger Bewegung im finalen integrierten Spielfenster erfolgt separat durch den koordinierenden Agenten. Der Knotenradius bleibt bewusst in Welt-cm konstant; eine hypothetisch skalierte Karten-Actor-Instanz skaliert die Detailplaneten, aber nicht diesen Radius. Die normale Spielkarte verwendet die Einheitskalierung.
