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
int32 GetSpeed() const;
void SetSpeed(int32 Speed); // 1,2,4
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

## Netz und Zeit

Nur Standalone/Server schreitet fort. Clientbefehle laufen zuverlässig über den
besessenen PlayerController. Der Server ersetzt die behauptete EmpireId durch
die zugewiesene Verbindung und validiert die Aktion. Ein replizierter GameState
verteilt begrenzte versionierte Bytes einschließlich Pause/Tempo. Laden und
Neustart sind in einer Netzpartie Host-Aufgaben.

Die Root-Uhr sammelt Bruchteile fester Schritte, verwirft Pausenzeit und stoppt
beim eintretenden Autopauseereignis. Vollständige Spielstände enthalten zusätzlich
zum Domain-Codec Uhrrest, Nutzer-/Ereignispause, Tempo und Optionen. Menüpause
bleibt eine vorübergehende UI-Eigenschaft.
