# Kampagne: Integrationsvertrag

Der normale Spielpfad verwendet **UPaxCampaignSubsystem** als einzige maßgebliche
Kampagnenfassade. Der alte UPaxSessionSubsystem-/FPaxGameState-Pfad bleibt für
DemoRound, den bestehenden reproduzierbaren Benchmark und Editor-Kompatibilität
isoliert. Widgets verändern niemals beide Zustände.

## Besitzer und Dateien

- Domain-Agent: neue `Source/PaxSim/FPaxCampaign*.h/.cpp`, eigene portable Tests
  und deren CMake-Ziel. Keine Engine-Typen oder Dateizugriffe.
- UI-Agent: neue `PaxAppShellWidget`- und Screen-Dateien, eigene Routingtests.
- Asset-Agent: erweiterte Generatoren und neue visuelle Baupläne/Komponenten;
  bestehende Asset-Indizes nicht mit Rumpf-IDs verwechseln.
- Root: neue `PaxCampaignSubsystem.h/.cpp`, Speicher/Uhr/Netzwerk, Integration in
  GameMode/Controller/Map/SystemDetail/Battle/AssetLibrary und alle Engine-Läufe.

## Daten

Kampagnen-Header werden vom Domain-Agent zuerst veröffentlicht. Namen dürfen
beim ersten Headerentwurf abgestimmt werden, danach Änderungen nur mit Nachricht
an die anderen Besitzer. Daten sind STL-Typen. Kataloge sind const lesbar.

- Rumpf-IDs: 1Arche,2Korvette,3Kreuzer,4Linienschiff,5Flaggschiff.
- Gebäude-IDs: bestehende1–6; Kernmodul6 ist der anfängliche Reaktor.
- PlanetId=`SystemId*10+OrbitIndex+1`, OrbitIndex0..2, Systeme1..N.
- EmpireId ist Spieler-/Besitzidentität. Spezieswahl ist davon unabhängig.
  Einzelspieler besitzt Empire0; Netzclients bekommen ihre ID vom Server.
- Jeder Auftrag bindet eine vollständige, unveränderliche Entwurfsrevision.
- Befehle liefern Erfolg, lesbaren Grund und bei Erzeugung eine stabile ID.
- Der Codec ist vollständig, versioniert, größenbegrenzt und validiert vor
  Übernahme. StateHash ist auf Host und Client identisch berechenbar.
- Feste Simulationsschritte dauern0,25Sekunden. Ereignisse tragen monotone IDs.

## Fassade für die UI

Die folgenden Root-Methoden werden nativ öffentlich angeboten. Die konkreten
Setup-/Command-Typen stammen aus dem gemeinsam veröffentlichten Domain-Header.

```cpp
bool HasActiveGame() const;
const FPaxCampaign* GetCampaign() const;
int32 GetPlayerEmpireId() const;
FString GetLastError() const;

bool NewCampaign(const FPaxCampaignSetup& Setup);
bool SubmitCommand(const FPaxCampaignCommand& Command);
bool SaveSlot(int32 Slot); // 1..5
bool LoadSlot(int32 Slot); // 1..5
TArray<FPaxCampaignSaveSlotInfo> GetSaveSlots() const;

bool IsPaused() const;
FString GetPauseReason() const;
void SetUserPaused(bool bPaused);
void SetMenuPaused(bool bPaused);
void AcknowledgeEventPause();
int32 GetSpeed() const; // Tempocode: 0 = 0,5×, 1 = 1×, 2 = 2×, 4 = 4×
double GetSpeedFactor() const; // Multiplikator: 0,5 / 1 / 2 / 4
void SetSpeed(int32 Speed); // 0,1,2,4
FString GetTimeText() const;

bool GetAutoPause(int32 EventKind) const;
void SetAutoPause(int32 EventKind, bool bEnabled);
bool HostCampaign(const FPaxCampaignSetup& Setup);
bool JoinCampaign(const FString& Address);
FString GetNetworkStatus() const;
bool IsNetworkClient() const;
```

`FPaxCampaignSaveSlotInfo`: Slot(int32),bExists(bool),bValid(bool),Title(FString),
Detail(FString),Timestamp(FDateTime). SaveSlot überschreibt nur den expliziten
Slot. UI bietet bei belegtem Slot eine eigene Bestätigung.

Native Delegates: `OnCampaignChanged` und `OnCampaignReplaced` ohne Argumente;
`OnClockChanged` für die günstige Kopfzeilenaktualisierung. Ein Seitenwechsel
verändert keine Domänendaten. Menüpause wird beim Verlassen der Menüs separat
aufgehoben und überschreibt weder Benutzer- noch Ereignispause.

Die UI besitzt den Routenzustand und eine öffentliche `ShowScreen`-/`ShowPlanet`
Schnittstelle für den PlayerController. Karteingaben werden nur auf strategischen
Routen zugelassen. Neue Partien/Laden melden den Ersatz an den GameMode, der
die Weltprojektion aus der Kampagne aufbaut. Die UI kann Fehlermeldungen anzeigen,
aber keine Freischaltungen oder Besitzerprüfungen lokal ersetzen.

## Kolonieverwaltung (Format 22)

Das optionale Profil `ColonyManagementVersion=1` ist in neuen Partien aktiv und
bleibt in alten Spielständen 0 (altes Format, ein Bauauftrag je Planet). Im
Profil gilt:

- Bauwarteschlange: bis zu `MaxBuildingQueue=8` Bauaufträge je Planet. Nur der
  erste Bauauftrag des Planeten läuft; die weiteren warten in Reihenfolge.
- Auftragsstorno: Befehl `CancelJob` (Job-Id in `DefinitionId`) entfernt einen
  eigenen Bau-, Schiffs- oder Umbauauftrag. Die Erstattung ist anteilig zur
  Restzeit: `PaidCost * RemainingTicks / TotalTicks`. Die gezahlten Kosten
  stehen dafür in `FPaxCampaignJob::PaidCost`.
- Kolonie-Autobau: Befehl `ColonyAutoBuild` (Planet in `PlanetId`, 1 an / 0 aus)
  setzt `FPaxCampaignPlanet::bAutoBuild`. Bei leerer Bauliste wählt der Autobau
  deterministisch das erste verfügbare und bezahlbare Gebäude (bevorzugt
  Energie, Bergbau, Forschung, Nahrung, Wohnraum).
- Beide Befehle sind für LAN-Clients freigegeben; der Host setzt die EmpireId.

## Entdeckungsziele (Format 23)

Das optionale Profil `DiscoveryVersion=1` ist in neuen Partien aktiv und bleibt
in alten Spielständen 0 (keine Entdeckungsziele, Format bleibt erhalten). Im
Profil gilt:

- Zwei deterministische Signale nahe der Heimatwelten (möglichst nicht im
  selben System wie ein Bergungsfund). Die Koordinaten sind als Signal auf der
  Sternenkarte bekannt; das Ziel selbst ist zunächst verdeckt.
- Aufdeckung: Ein eigenes intaktes Schiff im Zielsystem, das nicht im Transit,
  Gefecht oder Umbau ist und sich in Sensorreichweite des Systemzentrums
  befindet, setzt das Aufdeckungs-Bit seines Reiches. Das Ereignis
  `DiscoverySiteFound` wird ausgelöst.
- Entscheidung: Befehl `Discovery` mit `DestinationSystemId`, `ShipId` und
  `DefinitionId` (1 = Sensordaten, 2 = Material). Jedes Ziel ist genau einmal
  auflösbar. Material zahlt `DiscoveryMaterialsReward` sofort; Sensordaten
  decken alle Schiffe im Zielsystem dauerhaft über `CanDetectGalaxyShip` auf
  (Transit bleibt ausgenommen). Das Ereignis `DiscoveryResolved` wird ausgelöst.
- LAN: Der Befehl ist für Clients freigegeben; der Host setzt die EmpireId.
- UI: Entdeckungssignal in den Startzielen, Panel `DiscoveryPanel` im
  Galaxie-Overlay mit Kurs auf das Signal und den beiden sich ausschließenden
  Entscheidungen; verdeckte und offene Signale sind auf der Sternenkarte
  markiert.

## Stehende Flottenbefehle und Auto-Erkundung (Format 24)

Das optionale Profil `StandingOrdersVersion=1` ist in neuen Partien aktiv und
bleibt in alten Spielständen 0 (altes Format, keine stehenden Befehle). Im
Profil gilt:

- Flottenbefehle wie `FleetAssign`, `FleetTactic` und `DefendOrbit` bleiben als
  stehende Befehle gespeichert und wirken in jedem Tick erneut.
- Befehl `AutoExplore` (Definition 1 an / 0 aus) setzt je Schiff
  `bAutoExplore` und `AutoExploreTargetSystemId` dauerhaft in der Domäne. Ein
  einzelnes Schiff nutzt `ShipId`, eine atomare Flottengruppe `ShipIds`; beide
  Felder dürfen nicht gemischt werden. Der erste erfolgreiche Befehl stellt das
  Profil auf 1 und hebt das Speicherformat auf 24.
- Die Ausführung läuft deterministisch in `AdvanceOneTick()`: Das Schiff wählt
  das nächste unentdeckte, nicht reservierte Ziel (bevorzugt in Reichweite),
  fliegt in bis zu drei Sprüngen je Befehl dorthin und löscht den Befehl bei
  Erreichen, fehlendem Ziel oder Tod. Zielsysteme werden gegen parallele
  Erkundungen reserviert.
- Auto-Erkundung und Verteidigungsorbit schließen sich gegenseitig aus:
  `AutoExplore` löst eine bestehende Verteidigung (samt Flottenorbit, wenn kein
  anderer Verteidiger bleibt), `DefendOrbit` beendet die Auto-Erkundung der
  betroffenen Schiffe. Bestehende Navigationsbefehle werden beim Aktivieren
  beendet.
- LAN: `AutoExplore` ist für Clients freigegeben und läuft über denselben
  RPC-Pfad wie andere Befehle; der Host setzt die EmpireId. Host und Client
  berechnen denselben Tick, Snapshot und StateHash. Ein LAN-Client kann den
  Befehl nur für eigene Schiffe auslösen.
- Kompatibilität: Formate 1–23 bleiben unverändert lesbar; sie erhalten keine
  stehenden Befehle. Ein neues Feld wird nur mit Profil 1 geschrieben.

## Autobau-Schwerpunkt pro Kolonie (Format 25)

Der Kolonie-Autobau (`ColonyAutoBuild`, Profil `ColonyManagementVersion=1`) nutzt
je Planet einen gespeicherten Schwerpunkt `AutoBuildFocus`: 0 Ausgewogen,
1 Energie, 2 Forschung, 3 Industrie, 4 Wohnen. Der Standard 0 reproduziert die
bisherige Reihenfolge. Die übrigen Schwerpunkte bevorzugen passende
Gebäudepräfixe (`pb_kraft_`, `pb_labor_`, `pb_mine_`/`pb_fabrik_`/
`pb_raffinerie_`, `pb_wohn_`) und fallen danach auf die bisherige Reihenfolge und
den übrigen Katalog zurück. `CanBuilding` bleibt die letzte Instanz.

- Befehl `ColonyAutoBuildFocus` am Enum-Ende, Nutzlast `PlanetId` und
  `DefinitionId` (0–4); der Host setzt `EmpireId`. Ein Wechsel ändert laufende
  Aufträge nicht. Bei eingeschaltetem Autobau ohne laufenden Bauauftrag startet
  der Wechsel sofort einen passenden Auftrag.
- Format 25 wird geschrieben, sobald ein Planet einen Fokus ungleich 0 hat;
  sonst bleibt es beim bisherigen Format (z. B. 22 oder 24). Formate 1–24
  bleiben lesbar; alte Saves laden mit Fokus 0.
- `ValidateState` lehnt Foki außerhalb 0–4 sowie Foki ungleich 0 ohne
  `ColonyManagementVersion=1`, ohne erweiterten Katalog oder auf unbesiedelten
  oder zerstörten Planeten ab.
- Der Planeteninspektor zeigt die Fokusauswahl unter dem Autobau-Schalter.

## Netz und Zeit

Nur Standalone/Server schreitet fort. Clientbefehle laufen zuverlässig über den
besessenen PlayerController. Der Server ersetzt die behauptete EmpireId durch
die zugewiesene Verbindung und validiert die Aktion. Ein replizierter GameState
verteilt begrenzte versionierte Bytes einschließlich Pause/Tempo. Der Host legt
das Tempo fest; der Client übernimmt es aus dem Snapshot. Laden und
Neustart sind in einer Netzpartie Host-Aufgaben.

Die Root-Uhr sammelt Bruchteile fester Schritte, verwirft Pausenzeit und stoppt
beim eintretenden Autopauseereignis. Vollständige Spielstände enthalten zusätzlich
zum Domain-Codec Uhrrest, Nutzer-/Ereignispause, Tempo und Optionen. Menüpause
bleibt eine vorübergehende UI-Eigenschaft.

## Sternenkarte, Titelverkehr und Planungspause (1.0.11)

- **Sternenlayout und Routen:** `FGalaxyGenerator::Generate` ordnet Systeme in
  konzentrischen Ringen an (8: 2+6, 16: 5+11, 32: 5+11+16), mit fester
  Winkel-/Radiusstreuung, Spiegelung bei ungerader Seed-Parität und erhaltenen
  Namen/IDs. `GenerateRoutes` baut einen planaren, gradbegrenzten MST
  (max. Grad 3 bei 8 Systemen, sonst 4), ergänzt kreuzungsfreie
  Kürzeste-Wege-Kanten bis `ceil(N·1,375)` und stellt mindestens zwei
  Verbindungen je System her. Ausgabe ist normalisiert (`From < To`, sortiert).
- **Cache:** `FPaxCampaign::GetGalaxyRoutes()` liefert die gecachte Kantenliste
  (Signatur aus System-IDs und Rohkoordinaten). `GetNeighborSystemIds`,
  `GetSystemsWithinJumps` und `APaxGalaxyMapActor::BuildRoutes` verwenden
  denselben Cache; `SeparateStartingSystems` beendet sich früh, wenn die
  Heimatwelten bereits weit genug getrennt sind. Tests:
  `Pax.GalaxyMap.RouteGraph` (Konnektivität, Gradgrenzen, Planarität,
  Heimatabstand, Cache-Stabilität) und `Pax.GalaxyMap.Routes`.
- **Titelverkehr:** `APaxTitleSceneActor` führt zwei Schiffe analytisch
  (abhänig von der Präsentationszeit) durch `Hidden → WarpIn → Approach →
  Docked → Undock → Depart → WarpOut`. Jedes Schiff hat eigenen Warp-Blitz,
  Triebwerksschweif und eine Bucht mit reaktionsfähigem Licht; `Hidden` ist nur
  außerhalb des sichtbaren Fensters, und der Warp-Blitz überdeckt sowohl das
  Erscheinen (Warp-in) als auch das Verschwinden (Warp-out ab 78 % Fortschritt).
  Zwölf Stationslichter pulsieren, zwei davon als Buchtlichter nach
  Verkehrszustand. Sprung-Sounds werden als Flankenerkennung je Zyklus
  ausgelöst. Reduzierte Bewegung blendet allen Verkehr aus, friert die
  Präsentationszeit ein und hält die Lichter ruhig. Tests:
  `Pax.Campaign.FrontEnd.TitleTraffic` sowie die bestehenden Titel-Tests
  (Kamera, Raid, reduzierte Bewegung).
- **Planungspause:** Ein erfolgreicher interaktiver Start (`AskStart`/`StartNow`/
  `AskHost`/`HostNow` im `UPaxAppShellWidget`) setzt `UPaxCampaignSubsystem::SetPlanningPausePending`
  und `SetUserPaused(true)` und zeigt die Karte `PlanningPauseOverlay` in
  Arbeitsansichten. „Zeit starten“ (`StartClock`) löscht die Markierung und
  hebt die Pause über `RequestCampaignPause(false)` bzw. `SetAuthorityPause`
  auf. Jede andere Fortsetzung (Leertaste, Pause-Schaltfläche) löscht die
  Markierung ebenfalls; manuelles Pausieren öffnet die Karte nicht erneut.
  `NewCampaign`, `LoadSlot` und der Client-Pfad setzen keine Markierung und
  bleiben unverändert. Test: `Pax.Campaign.UI.PlanningPause`.
- **Mauszeiger:** `UPaxCursorWidget` zeichnet 48×48-Software-Cursor für zwölf
  `EMouseCursor`-Zustände mit Hotspot in der Mitte. Der lokale
  `APaxGalaxyPlayerController` registriert sie in `BeginPlay` über
  `UGameViewportClient::SetSoftwareCursorWidget` und entfernt sie in `EndPlay`.
  Test: `Pax.Campaign.FrontEnd.CursorWidget`; Registrierung wird im Log mit
  `PAX_SOFTWARE_CURSORS registered=12` bestätigt.
- **Töne:** UI-Trims `Hover=-8 dB`, `Focus=-9,5 dB`, `Close=-4,5 dB`; Bus- und
  Cue-Kalibrierung bleiben sonst unverändert.
