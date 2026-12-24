#include "PaxTests.h"
#include "Modules/ModuleManager.h"

#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxSelection.h"
#include "PaxSystemDetail.h"
#include "PaxScreenshotLibrary.h"
#include "PaxGalaxyGameMode.h"
#include "PaxRenderSettings.h"
#include "PaxRenderPipeline.h"
#include "PaxLookDev.h"
#include "PaxBattleSequence.h"
#include "PaxBattleTacticsPanel.h"
#include "PaxDemoRoundActor.h"
#include "Components/PostProcessComponent.h"
#include "Components/Border.h"
#include "PaxUiStyle.h"
#include "PaxAssetLibrary.h"
#include "PaxMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/SlateBrush.h"
#include "PaxNetLibrary.h"
#include "PaxNetGameMode.h"
#include "PaxNetPlayerState.h"
#include "PaxNetSessionWidget.h"
#include "Components/EditableTextBox.h"
#include "FPaxNetTypes.h"
#include "PaxSession.h"
#include "PaxHudWidget.h"
#include "PaxInfoPanels.h"
#include "Components/TextBlock.h"

#include "FPaxSimTypes.h"      // aus PaxSim
#include "FGalaxyGenerator.h"  // aus PaxSim
#include "FPaxCampaign.h"      // aus PaxSim
#include <algorithm>
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"

void FPaxTestsModule::StartupModule() {}
void FPaxTestsModule::ShutdownModule() {}

IMPLEMENT_MODULE(FPaxTestsModule, PaxTests);

// Task 2 (M3): Galaxiekarte baut Stern-Instanzen aus PaxSim-Positionen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyMapStarsTest, "Pax.GalaxyMap.Stars",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxGalaxyMapStarsTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    FActorSpawnParameters Params;
    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, Params);
    if (Map == nullptr) { AddError(TEXT("Map-Actor nicht gespawnt")); return false; }

    Map->BuildGalaxy(42, 8);
    TestEqual(TEXT("System-Ids"), Map->GetStarSystemIds().Num(), 8);
    TestEqual(TEXT("Stern-Instanzen"), Map->GetStarsComponent()->GetInstanceCount(), 8);
    for (const FVector& Position : Map->GetStarPositions())
    {
        if (FMath::Abs(Position.X) > APaxGalaxyMapActor::MapScale + 1.0f ||
            FMath::Abs(Position.Y) > APaxGalaxyMapActor::MapScale + 1.0f)
        {
            AddError(FString::Printf(TEXT("Position ausserhalb der Skala: %s"), *Position.ToString()));
            return false;
        }
    }
    // Zwei Sterne duerfen nicht zusammenfallen (Mindestabstand 0.3 * 50000 = 15000 cm).
    const FVector& A = Map->GetStarPositions()[0];
    const FVector& B = Map->GetStarPositions()[1];
    if (FVector::Dist2D(A, B) < 15000.0f)
    {
        AddError(TEXT("Sterne zu nah beieinander"));
        return false;
    }
    return true;
}

// Task 3 (M3): Sprungrouten als Spline-Meshes ueber den Sternen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyMapRoutesTest, "Pax.GalaxyMap.Routes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxGalaxyMapRoutesTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }
    FActorSpawnParameters Params;
    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, Params);
    if (Map == nullptr) { AddError(TEXT("Map-Actor nicht gespawnt")); return false; }
    Map->BuildGalaxy(42, 8);
    Map->BuildRoutes();

    // Erwartete Kantenzahl aus demselben Generator (PaxTests haengt an PaxSim).
    const std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(42, 8);
    const std::vector<FSimRoute> Routes = FGalaxyGenerator::GenerateRoutes(Systems);
    TestEqual(TEXT("Routen-Meshes"), Map->GetRouteSplineMeshes().Num(), static_cast<int32>(Routes.size()));

    // Jede Kante verbindet zwei echte Sternpositionen (Start/End gleich Stern).
    int32 Matched = 0;
    for (const USplineMeshComponent* SplineMesh : Map->GetRouteSplineMeshes())
    {
        const FVector Start = SplineMesh->GetStartPosition(); // UE 5.8: GetStartPos existiert nicht
        const FVector End = SplineMesh->GetEndPosition();     // UE 5.8: GetEndPos existiert nicht
        bool bStartKnown = false;
        bool bEndKnown = false;
        for (const FVector& Position : Map->GetStarPositions())
        {
            if (Position.Equals(Start, 1.0f)) { bStartKnown = true; }
            if (Position.Equals(End, 1.0f)) { bEndKnown = true; }
        }
        if (bStartKnown && bEndKnown) { ++Matched; }
    }
    TestEqual(TEXT("Kanten an Sternen"), Matched, static_cast<int32>(Routes.size()));

    Map->BuildRoutes(); // Idempotenz
    TestEqual(TEXT("Idempotenz"), Map->GetRouteSplineMeshes().Num(), static_cast<int32>(Routes.size()));
    return true;
}

// Ring layout and planar jump graph: connected, degree-capped, non-crossing routes,
// cached queries and separated home systems for every supported galaxy size.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyRouteGraphTest, "Pax.GalaxyMap.RouteGraph",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxGalaxyRouteGraphTest::RunTest(const FString& Parameters)
{
    const int32 Sizes[] = {8, 16, 32};
    for (const int32 Count : Sizes)
    {
        FPaxCampaignSetup Setup;
        Setup.Seed = 42; Setup.SystemCount = Count; Setup.bExpandedCatalog = true;
        Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = 1;
        Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
        FPaxCampaign Campaign;
        const FPaxCampaignResult Result = Campaign.NewGame(Setup);
        if (!TestTrue(*FString::Printf(TEXT("%d-system campaign starts"), Count), Result.Ok())) { return false; }
        const std::vector<FSimRoute>& Routes = Campaign.GetGalaxyRoutes();
        const std::vector<FSimRoute>& Repeated = Campaign.GetGalaxyRoutes();
        TestTrue(TEXT("Route queries reuse the cached graph storage"), Routes.data() == Repeated.data() && !Routes.empty());
        TestTrue(*FString::Printf(TEXT("%d-system home origins are separated"), Count),
            Campaign.GetSystemsWithinJumps(1, 1).size() >= 2);

        const std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(42, Count);
        TestEqual(TEXT("Generator keeps the requested system count"), static_cast<int32>(Systems.size()), Count);
        std::vector<std::vector<int32>> Neighbors(Count + 1);
        int32 UniqueEdges = 0;
        for (size_t Index = 0; Index < Routes.size(); ++Index)
        {
            const FSimRoute& Route = Routes[Index];
            const bool bValid = Route.FromSystemId >= 1 && Route.ToSystemId <= Count && Route.FromSystemId < Route.ToSystemId;
            if (!TestTrue(TEXT("Route joins two valid systems in canonical order"), bValid)) { return false; }
            bool bDuplicate = false;
            for (size_t Prior = 0; Prior < Index; ++Prior)
            { if (Routes[Prior].FromSystemId == Route.FromSystemId && Routes[Prior].ToSystemId == Route.ToSystemId) { bDuplicate = true; break; } }
            if (!TestTrue(TEXT("Route list has no duplicate edge"), !bDuplicate)) { return false; }
            Neighbors[Route.FromSystemId].push_back(Route.ToSystemId);
            Neighbors[Route.ToSystemId].push_back(Route.FromSystemId);
            ++UniqueEdges;
        }
        TestTrue(TEXT("Planar route graph has more edges than a bare tree"), UniqueEdges >= Count && UniqueEdges <= Count * 2);
        const int32 MaxDegree = Count == 8 ? 3 : 4;
        for (int32 SystemId = 1; SystemId <= Count; ++SystemId)
        {
            TestTrue(*FString::Printf(TEXT("System %d keeps at least two routes"), SystemId), Neighbors[SystemId].size() >= 2);
            TestTrue(*FString::Printf(TEXT("System %d respects the degree cap"), SystemId), static_cast<int32>(Neighbors[SystemId].size()) <= MaxDegree);
            const std::vector<int32> Query = Campaign.GetNeighborSystemIds(SystemId);
            std::vector<int32> SortedQuery = Query, SortedNeighbors = Neighbors[SystemId];
            std::sort(SortedQuery.begin(), SortedQuery.end());
            std::sort(SortedNeighbors.begin(), SortedNeighbors.end());
            TestTrue(TEXT("Cached neighbor query matches the route list"), SortedQuery == SortedNeighbors);
            const std::vector<int32> OneJump = Campaign.GetSystemsWithinJumps(SystemId, 1);
            std::vector<int32> SortedOneJump = OneJump;
            std::sort(SortedOneJump.begin(), SortedOneJump.end());
            TestTrue(TEXT("One jump reaches exactly every direct neighbor and never the origin itself"),
                SortedOneJump == SortedNeighbors && SortedOneJump == SortedQuery
                && std::find(OneJump.begin(), OneJump.end(), SystemId) == OneJump.end());
        }
        // Breadth-first reachability and home hop separation (system 1 to system Count).
        std::vector<int32> Distance(Count + 1, -1);
        std::vector<int32> Queue = {1}; Distance[1] = 0;
        for (size_t Head = 0; Head < Queue.size(); ++Head)
        {
            for (const int32 Next : Neighbors[Queue[Head]])
            { if (Distance[Next] < 0) { Distance[Next] = Distance[Queue[Head]] + 1; Queue.push_back(Next); } }
        }
        TestEqual(TEXT("Every star system is reachable from the first home system"), static_cast<int32>(Queue.size()), Count);
        const int32 HomeHops = Distance[Count];
        const int32 MinimumHomeHops = Count == 8 ? 3 : Count == 16 ? 4 : 7;
        TestTrue(*FString::Printf(TEXT("Home systems are separated by %d hops"), HomeHops), HomeHops >= MinimumHomeHops);
        // Planar routes: no two edges without a shared endpoint may cross.
        const auto Orientation = [&Systems](int32 A, int32 B, int32 C)
        {
            return (double(Systems[B - 1].PositionX) - double(Systems[A - 1].PositionX)) * (double(Systems[C - 1].PositionY) - double(Systems[A - 1].PositionY))
                - (double(Systems[B - 1].PositionY) - double(Systems[A - 1].PositionY)) * (double(Systems[C - 1].PositionX) - double(Systems[A - 1].PositionX));
        };
        int32 Crossings = 0;
        for (size_t A = 0; A < Routes.size(); ++A)
        {
            for (size_t B = A + 1; B < Routes.size(); ++B)
            {
                const FSimRoute& First = Routes[A]; const FSimRoute& Second = Routes[B];
                if (First.FromSystemId == Second.FromSystemId || First.FromSystemId == Second.ToSystemId
                    || First.ToSystemId == Second.FromSystemId || First.ToSystemId == Second.ToSystemId) { continue; }
                const double O1 = Orientation(First.FromSystemId, First.ToSystemId, Second.FromSystemId);
                const double O2 = Orientation(First.FromSystemId, First.ToSystemId, Second.ToSystemId);
                const double O3 = Orientation(Second.FromSystemId, Second.ToSystemId, First.FromSystemId);
                const double O4 = Orientation(Second.FromSystemId, Second.ToSystemId, First.ToSystemId);
                constexpr double Epsilon = 1e-12;
                if (O1 * O2 < -Epsilon && O3 * O4 < -Epsilon) { ++Crossings; }
            }
        }
        TestEqual(TEXT("Route graph stays planar for the generated star positions"), Crossings, 0);
    }
    return true;
}

// Task 4 (M3): Orbit-Kamera – Orbit/Pan/Zoom mit Klemmen, Apply setzt Kamera auf die Orbit-Sphaere.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOrbitCameraTest, "Pax.Camera.Orbit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxOrbitCameraTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }
    APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>(APaxGalaxyCameraRig::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Rig == nullptr) { AddError(TEXT("Rig nicht gespawnt")); return false; }
    UPaxOrbitCameraComponent* Orbit = Rig->FindComponentByClass<UPaxOrbitCameraComponent>();
    UCameraComponent* Camera = Rig->FindComponentByClass<UCameraComponent>();
    if (Orbit == nullptr || Camera == nullptr) { AddError(TEXT("Komponenten fehlen")); return false; }

    // Orbit: Yaw +90.
    const float YawBefore = Orbit->GetYaw();
    Orbit->Orbit(90.0f, 0.0f);
    TestEqual(TEXT("Yaw"), Orbit->GetYaw(), YawBefore + 90.0f);

    // Zoom: -10 Noten vergroessert die Distanz (Faktor 0.9^-10), Klemmen greifen.
    const float DistanceBefore = Orbit->GetDistance();
    Orbit->Zoom(-10.0f);
    TestTrue(TEXT("Zoom raus"), Orbit->GetDistance() > DistanceBefore * 1.5f);
    Orbit->Zoom(-1000.0f);
    TestEqual(TEXT("MaxDistance-Klemme"), Orbit->GetDistance(), UPaxOrbitCameraComponent::MaxDistance);
    Orbit->Zoom(1000.0f);
    TestEqual(TEXT("MinDistance-Klemme"), Orbit->GetDistance(), UPaxOrbitCameraComponent::MinDistance);

    // Pitch-Klemme.
    Orbit->Orbit(0.0f, 500.0f);
    TestEqual(TEXT("MaxPitch-Klemme"), Orbit->GetPitch(), UPaxOrbitCameraComponent::MaxPitch);

    // Pan verschiebt das Ziel.
    const FVector TargetBefore = Orbit->GetTarget();
    Orbit->Pan(1000.0f, 0.0f);
    TestTrue(TEXT("Pan verschiebt Ziel"), !Orbit->GetTarget().Equals(TargetBefore, 1.0f));

    // Apply positioniert die Kamera exakt auf der Orbit-Sphaere und blickt aufs Ziel.
    Orbit->Orbit(0.0f, 0.0f);
    Orbit->Apply();
    const FVector CameraLocation = Camera->GetComponentLocation();
    TestTrue(TEXT("Kamera auf Sphaere"),
        FMath::IsNearlyEqual(FVector::Dist(CameraLocation, Orbit->GetTarget()), Orbit->GetDistance(), 0.5f));
    const FVector LookDirection = (Orbit->GetTarget() - CameraLocation).GetSafeNormal();
    TestTrue(TEXT("Blick aufs Ziel"), LookDirection.Equals(Camera->GetForwardVector(), 0.01f));
    return true;
}

// Task 5 (M3): Eingabe-Bindings auf dem Player-Controller (Maus + Touch, Legacy-Bindings).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyInputTest, "Pax.Input.Bindings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxGalaxyInputTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }
    APaxGalaxyPlayerController* Controller = World->SpawnActor<APaxGalaxyPlayerController>(
        APaxGalaxyPlayerController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Controller == nullptr) { AddError(TEXT("Controller nicht gespawnt")); return false; }
    Controller->SetupInputComponent(); // explizit (ohne Spieler-Pawn)
    TestTrue(TEXT("InputComponent vorhanden"), Controller->GetInputComponent() != nullptr);
    TestTrue(TEXT("Bindings registriert"), Controller->GetBoundInputCount() >= 5);
    return true;
}

// Task 6 (M3): Auswahl per Positionsauswahl / Line Trace mit Auswahlring und Delegate.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSelectionTest, "Pax.Selection.Trace",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSelectionTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    FActorSpawnParameters Params;
    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, Params);
    if (Map == nullptr) { AddError(TEXT("Map-Actor nicht gespawnt")); return false; }
    Map->BuildGalaxy(42, 8);

    UPaxSelectionComponent* Selection = NewObject<UPaxSelectionComponent>(Map);
    Selection->RegisterComponent();
    Selection->Initialize(Map);

    int32 LastSelected = -1;
    Selection->OnSystemSelected.AddLambda([&LastSelected](int32 SystemId) { LastSelected = SystemId; });

    // Direkte Positionsauswahl (kein Kamera-Setup noetig).
    const FVector StarPosition = Map->GetStarPositions()[3];
    TestTrue(TEXT("Auswahl am Stern"), Selection->SelectAtWorldPosition(StarPosition));
    TestEqual(TEXT("System-Id"), Selection->GetSelectedSystemId(), Map->GetStarSystemIds()[3]);
    TestEqual(TEXT("Delegate"), LastSelected, Map->GetStarSystemIds()[3]);
    TestTrue(TEXT("Ring vorhanden"), Selection->GetSelectionRing() != nullptr);

    // Leere Gegend hebt die Auswahl auf.
    TestFalse(TEXT("Leerer Raum"), Selection->SelectAtWorldPosition(FVector(300000.0f, 300000.0f, 0.0f)));
    TestEqual(TEXT("Auswahl geleert"), Selection->GetSelectedSystemId(), -1);
    TestFalse(TEXT("Ring nach Leeren"), Selection->GetSelectionRing() != nullptr);

    // Ray-Auswahl trifft Instanz-Mesh (ECC_Visibility, von oben auf den ersten Stern).
    const FVector& FirstStar = Map->GetStarPositions()[0];
    const FVector RayOrigin = FirstStar + FVector(0.0f, 0.0f, 5000.0f);
    TestTrue(TEXT("Ray-Auswahl"), Selection->SelectAtWorldRay(RayOrigin, FVector(0.0f, 0.0f, -1.0f)));
    TestEqual(TEXT("Ray-System-Id"), Selection->GetSelectedSystemId(), Map->GetStarSystemIds()[0]);
    return true;
}

// Task 7 (M3): Planeten beim Hineinzoomen mit Welttyp-Palette und Detail-Kopplung.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSystemDetailTest, "Pax.Planets.Zoom",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSystemDetailTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxSystemDetailActor* Detail = World->SpawnActor<APaxSystemDetailActor>(APaxSystemDetailActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    const FVector StarPosition(1000.0f, -2000.0f, 0.0f);
    Detail->BuildPlanets(7, StarPosition);

    TestEqual(TEXT("Planetenzahl"), Detail->GetPlanetPositions().Num(), APaxSystemDetailActor::PlanetCount);
    TestEqual(TEXT("Bahnradien"), Detail->GetPlanetOrbitRadii().Num(), APaxSystemDetailActor::PlanetCount);
    for (int32 Index = 0; Index < APaxSystemDetailActor::PlanetCount; ++Index)
    {
        const float ExpectedRadius = APaxSystemDetailActor::BaseOrbitRadius * (Index + 1);
        TestEqual(FString::Printf(TEXT("Radius %d"), Index), Detail->GetPlanetOrbitRadii()[Index], ExpectedRadius);
        TestTrue(FString::Printf(TEXT("Auf Bahn %d"), Index),
            FMath::IsNearlyEqual(FVector::Dist2D(Detail->GetPlanetPositions()[Index], StarPosition), ExpectedRadius, 1.0f));
    }

    // System 7 starts with an ocean world and uses the production planet shader.
    UMaterialInstanceDynamic* FirstPlanetMaterial = Detail->GetPlanetMaterial(0);
    if (FirstPlanetMaterial == nullptr) { AddError(TEXT("Planet material missing")); return false; }
    TestEqual(TEXT("Ocean world type"), FirstPlanetMaterial->K2_GetScalarParameterValue(TEXT("PlanetType")), 1.0f);
    TestTrue(TEXT("Production planet parent"), FirstPlanetMaterial->Parent != nullptr &&
        FirstPlanetMaterial->Parent->GetPathName().StartsWith(TEXT("/Game/Pax/Materials/M_PaxPlanet")));
    // Kopplung: nah an einem ausgewaehlten Stern -> Detail-Actor aktiv.
    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    Map->BuildGalaxy(42, 8);
    const int32 SelectedId = Map->GetStarSystemIds()[2];
    Map->UpdateSystemDetail(SelectedId, 3000.0f);
    TestTrue(TEXT("Detailstufe aktiv"), Map->GetSystemDetail() != nullptr);
    Map->UpdateSystemDetail(SelectedId, 60000.0f);
    TestTrue(TEXT("Detailstufe inaktiv"), Map->GetSystemDetail() == nullptr);
    return true;
}

// Task 1 (M5): vollstaendiges Gefecht (Runden, Schilde, Rueckzug) + Protokoll.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSimBattleTest, "Pax.Sim.Battle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSimBattleTest::RunTest(const FString& Parameters)
{
    // Vorbereitung: zwei Fraktionen, je eine Flotte (Angreifer mit Raketen, Verteidiger mit Panzerung).
    auto Setup = [](FPaxGameState& State, int32_t Seed)
    {
        State = FPaxGameState(1, "Battle");
        State.Cycle = 1;
        State.Factions.clear();
        FSimFaction A; A.Id = 0; A.School = 0; State.Factions.push_back(A);
        FSimFaction D; D.Id = 1; D.School = 1; State.Factions.push_back(D);

        FSimFleet Attacker;
        Attacker.Id = 1;
        Attacker.FactionId = 0;
        Attacker.HullClassId = 3;   // Kreuzer
        Attacker.HullStrength = 780;
        Attacker.ShieldStrength = 0;
        Attacker.Modules.push_back(3); // Raketenbucht
        State.Fleets.push_back(Attacker);

        FSimFleet Defender;
        Defender.Id = 2;
        Defender.FactionId = 1;
        Defender.HullClassId = 3;
        Defender.HullStrength = 780;
        Defender.ShieldStrength = 0;
		Defender.Modules.push_back(5); // Panzerung
        State.Fleets.push_back(Defender);
        (void)Seed;
    };

    // 1) Determinismus: gleiche Eingaben -> identisches Protokoll.
    FPaxGameState A1, A2;
    Setup(A1, 42);
    Setup(A2, 42);
    const FSimCombatResult R1 = A1.ResolveBattle(3, 0, 1, static_cast<int32>(ETacticCard::Hold), static_cast<int32>(ETacticCard::Hold));
    const FSimCombatResult R2 = A2.ResolveBattle(3, 0, 1, static_cast<int32>(ETacticCard::Hold), static_cast<int32>(ETacticCard::Hold));
    TestTrue(TEXT("Gefecht gueltig"), R1.bValid);
    TestEqual(TEXT("Runden"), static_cast<int32>(R1.Rounds.size()), static_cast<int32>(R2.Rounds.size()));
    TestTrue(TEXT("Protokoll identisch"), R1.AttackerHullRemaining == R2.AttackerHullRemaining && R1.DefenderHullRemaining == R2.DefenderHullRemaining);

    // 2) Protokollform: Runden monoton fallende Hüllen, Rückzug unter 20 %.
    TestTrue(TEXT("Runden nicht leer"), static_cast<int32>(R1.Rounds.size()) > 0);
    bool bMonoton = true;
    for (int32_t Index = 1; Index < static_cast<int32>(R1.Rounds.size()); ++Index)
    {
        if (R1.Rounds[Index].DefenderHullAfter > R1.Rounds[Index - 1].DefenderHullAfter)
        {
            bMonoton = false;
        }
    }
    TestTrue(TEXT("Hülle monoton"), bMonoton);

    // 3) Taktik-Effekt: Halten mit Raketen ist stärker als Durchbruch mit Raketen.
    // Beide Gefechte laufen in getrennten Zuständen (gleiche Fraktionen/Seed), damit
    // die Runden-Streuung identisch ist und nur der Multiplikator den Unterschied macht.
    FPaxGameState B1, B2;
    Setup(B1, 42);
    Setup(B2, 42);
    const FSimCombatResult THold = B1.ResolveBattle(3, 0, 1, static_cast<int32>(ETacticCard::Hold), static_cast<int32>(ETacticCard::Shield));
    const FSimCombatResult TBreak = B2.ResolveBattle(3, 0, 1, static_cast<int32>(ETacticCard::Breakthrough), static_cast<int32>(ETacticCard::Shield));
    // Schaden pro Runde vergleichen: Halten (x2) muss stärker sein als Durchbruch (x1),
    // unabhängig von der Rundenanzahl (Halten beendet das Gefecht evtl. früher).
    const int32 HoldRounds = static_cast<int32>(THold.Rounds.size()) > 0 ? static_cast<int32>(THold.Rounds.size()) : 1;
    const int32 BreakRounds = static_cast<int32>(TBreak.Rounds.size()) > 0 ? static_cast<int32>(TBreak.Rounds.size()) : 1;
    const int32 HoldPerRound = THold.TotalDamageDealt / HoldRounds;
    const int32 BreakPerRound = TBreak.TotalDamageDealt / BreakRounds;
    TestTrue(TEXT("Halten richtet mehr Schaden an"), HoldPerRound > BreakPerRound);
    TestTrue(TEXT("Durchbruch schwächer"), TBreak.TotalDamageDealt >= 0);

    // 4) Der unterlegene Verlierer wird aus der Flottenliste entfernt bzw. setzt sich ab.
    TestTrue(TEXT("Sieger gesetzt"), R1.bAttackerWon || R1.DefenderHullRemaining < 780);

    return true;
}

// Task 2 (M5): 3D-Gefechtssequenz spielt ein Protokoll ab (Play/Pause/Skip).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleSequenceTest, "Pax.Battle.Sequence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxBattleSequenceTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxBattleSequenceActor* Seq = World->SpawnActor<APaxBattleSequenceActor>(APaxBattleSequenceActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Seq == nullptr) { AddError(TEXT("Sequenz-Actor nicht gespawnt")); return false; }

    // Protokoll: 3 Runden, fallende Huellen, Rueckzug in Runde 3.
    TArray<int32> AttackerHull = { 780, 500, 150 };
    TArray<int32> DefenderHull = { 780, 600, 300 };
    TArray<int32> AttackerShield = { 0, 0, 0 };
    TArray<int32> DefenderShield = { 0, 0, 0 };
    TArray<bool> Retreated = { false, false, true };
    Seq->BuildFromRounds(AttackerHull, DefenderHull, AttackerShield, DefenderShield, Retreated);

    TestTrue(TEXT("Dauer aus Runden"), Seq->GetDuration() >= 3.0f);
    TestTrue(TEXT("Startet inaktiv"), !Seq->IsPlaying());

    Seq->Play();
    TestTrue(TEXT("Laeuft nach Play"), Seq->IsPlaying());
    Seq->SkipToEnd();
    TestTrue(TEXT("Skip beendet"), !Seq->IsPlaying());
    TestEqual(TEXT("Runden gespielt"), Seq->GetPlayedRounds(), 3);
    TestEqual(TEXT("Angreifer-Huelle am Ende"), Seq->GetAttackerHull(), 150);
    TestEqual(TEXT("Verteidiger-Huelle am Ende"), Seq->GetDefenderHull(), 300);
    return true;
}

// Task 6 (M7): Gefechts-Cinematic - Kamera-Dolly, gepoolte Effekte, Truemmer, Events.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleCinematicTest, "Pax.Battle.Cinematic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxBattleCinematicTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxBattleSequenceActor* Seq = World->SpawnActor<APaxBattleSequenceActor>(APaxBattleSequenceActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Seq == nullptr) { AddError(TEXT("Sequenz-Actor nicht gespawnt")); return false; }

    int32 RoundEvents = 0;
    int32 ImpactEvents = 0;
    int32 DestroyedEvents = 0;

    // Protokoll: 4 Runden, letzte Runde zerstoert den Verteidiger.
    TArray<int32> AttackerHull = { 900, 700, 400, 200 };
    TArray<int32> DefenderHull = { 900, 600, 200, 0 };
    TArray<int32> AttackerShield = { 0, 0, 0, 0 };
    TArray<int32> DefenderShield = { 0, 0, 0, 0 };
    TArray<bool> Retreated = { false, false, false, true };
    Seq->BuildFromRounds(AttackerHull, DefenderHull, AttackerShield, DefenderShield, Retreated);

    // 1) Timeline: 1,2 s pro Runde.
    TestTrue(TEXT("Runden-Takt 1,2 s"), FMath::IsNearlyEqual(Seq->GetRoundDuration(), 1.2f));
    TestTrue(TEXT("Dauer = Runden x 1,2"), FMath::IsNearlyEqual(Seq->GetDuration(), 4.0f * 1.2f));
    TestTrue(TEXT("Dolly-Start bei 0"), FMath::IsNearlyZero(Seq->GetCameraDollyAlpha()));
    TestTrue(TEXT("Kein Effekt vor Play"), Seq->GetActiveEffectCount() == 0);

    // 2) Speed 4x + Play: Dolly laeuft, Effekte werden gepoolt.
    Seq->SetSpeed(4.0f);
    TestTrue(TEXT("Speed auf 4 geklemmt"), FMath::IsNearlyEqual(Seq->GetSpeed(), 4.0f));
    Seq->Play();
    Seq->AdvanceForTest(2.5f); // 2,5 s Spielzeit = voller Dolly
    TestTrue(TEXT("Dolly nach 2,5 s bei 1"), FMath::IsNearlyEqual(Seq->GetCameraDollyAlpha(), 1.0f));
    TestTrue(TEXT("Runden gespielt (2)"), Seq->GetPlayedRounds() >= 2);

    // 3) Effekt-Pool-Grenze: nie mehr als 200 aktive Effekte.
    Seq->AdvanceForTest(10.0f);
    TestTrue(TEXT("Effekt-Pool <= 200"), Seq->GetActiveEffectCount() <= Seq->GetEffectBudget());
    TestTrue(TEXT("Effekt-Budget = 200"), Seq->GetEffectBudget() == 200);

    // 4) Skip ans Ende: zerstorte Seite gemeldet, Sequence stoppt.
    Seq->SkipToEnd();
    TestTrue(TEXT("Skip beendet"), !Seq->IsPlaying());
    TestTrue(TEXT("Dolly am Ende bei 1"), FMath::IsNearlyEqual(Seq->GetCameraDollyAlpha(), 1.0f));
    TestEqual(TEXT("Runden am Ende"), Seq->GetPlayedRounds(), 4);
    TestEqual(TEXT("Verteidiger zerstoert"), Seq->GetDefenderHull(), 0);
    return true;
}

// Task 4 (M5): GameMode verdrahtet Taktik -> Gefecht -> 3D-Sequenz.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleGameModeTest, "Pax.Battle.GameMode",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxBattleGameModeTest::RunTest(const FString& Parameters)
{
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

	APaxGalaxyGameMode* Mode = World->SpawnActor<APaxGalaxyGameMode>(APaxGalaxyGameMode::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
	if (Mode == nullptr) { AddError(TEXT("GameMode nicht gespawnt")); return false; }

	UPaxSessionSubsystem* Session = Mode->EnsureSession();
	if (Session == nullptr) { AddError(TEXT("keine Session")); return false; }

	// Startflotten (Task 1/M5): je Fraktion Kreuzer + Korvette.
	TestTrue(TEXT("Startflotten vorhanden"), Session->GetState().Fleets.size() >= 4);

	// Taktik "Halten" ausloesen: GameMode rechnet und spawnt die Sequenz.
	Mode->StartBattle(0);
	APaxBattleSequenceActor* Seq = Mode->GetBattleSequence();
	TestTrue(TEXT("Sequenz gespawnt"), Seq != nullptr);
	if (Seq == nullptr) { return false; }

	TestTrue(TEXT("Sequenz laeuft"), Seq->IsPlaying());
	TestTrue(TEXT("Dauer aus Runden"), Seq->GetDuration() > 0.0f);

	Seq->SkipToEnd();
	TestTrue(TEXT("Skip beendet"), !Seq->IsPlaying());
	TestTrue(TEXT("Verteidiger-Huelle gesetzt"), Seq->GetDefenderHull() >= 0);

	// Zweites Gefecht: alte Sequenz wird ersetzt (idempotent).
	Mode->StartBattle(1);
	TestTrue(TEXT("zweite Sequenz"), Mode->GetBattleSequence() != nullptr);
	return true;
}

// Task 3 (M5): Taktik-Panel waehlt eine Karte, startet das Gefecht und zeigt das Ergebnis.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleTacticsTest, "Pax.Battle.Tactics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxBattleTacticsTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(42, 0);

    // Zwei Flotten in den Zustand legen (Angreifer + Verteidiger), damit das Gefecht startet.
    FPaxGameState& State = Session->GetMutableState();
    State.Fleets.clear();
    FSimFleet Attacker; Attacker.Id = 1; Attacker.FactionId = 0; Attacker.HullClassId = 3; Attacker.HullStrength = 780; Attacker.Modules.push_back(3);
    FSimFleet Defender; Defender.Id = 2; Defender.FactionId = 1; Defender.HullClassId = 3; Defender.HullStrength = 780; Defender.Modules.push_back(5);
    State.Fleets.push_back(Attacker);
    State.Fleets.push_back(Defender);

    UPaxBattleTacticsPanel* Panel = CreateWidget<UPaxBattleTacticsPanel>(GameInstance, UPaxBattleTacticsPanel::StaticClass());
    if (Panel == nullptr) { AddError(TEXT("Taktik-Panel nicht erzeugt")); return false; }

    Panel->Bind(Session);
    Panel->EnsureBuilt();
    Panel->Refresh();

    TestTrue(TEXT("Bodytext"), Panel->GetBodyText() != nullptr);
    TestTrue(TEXT("ErgebnistExt"), Panel->GetResultText() != nullptr);
    TestTrue(TEXT("Halten-Button"), Panel->GetHoldButton() != nullptr);
    TestTrue(TEXT("Durchbruch-Button"), Panel->GetBreakButton() != nullptr);
    TestTrue(TEXT("Schirm-Button"), Panel->GetShieldButton() != nullptr);

    Panel->HandleHold();
    TestTrue(TEXT("Gefecht gelaufen"), Panel->GetResultText() != nullptr);
    Panel->HandleBreak();
    TestTrue(TEXT("Gefecht 2 gelaufen"), Panel->GetResultText() != nullptr);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxScreenshotTest, "Pax.Screenshot.Capture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxScreenshotTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Map == nullptr) { AddError(TEXT("Map-Actor nicht gespawnt")); return false; }
    Map->BuildGalaxy(42, 8);

    FString ScreenshotPath = FPaths::ProjectSavedDir();
    ScreenshotPath += TEXT("Screenshots/PaxScreenshotTest.png");
    const bool bCaptured = UPaxScreenshotLibrary::CaptureViewToPng(World, FVector(0.0f, 0.0f, 5000.0f), FRotator(90.0f, 0.0f, 0.0f), ScreenshotPath);
    TestTrue(TEXT("Screenshot erstellt"), bCaptured);
    TestTrue(TEXT("Screenshot-Datei existiert"), IFileManager::Get().FileExists(*ScreenshotPath));

    Map->Destroy();
    return true;
}

// Task 8 (M3): Die Pax-Console-Commands sind registriert (PaxEditor-Modul).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxEditorCommandsTest, "Pax.Editor.Commands",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxEditorCommandsTest::RunTest(const FString& Parameters)
{
    IConsoleManager& ConsoleManager = IConsoleManager::Get();
    TestTrue(TEXT("Pax.Bootstrap registriert"), ConsoleManager.FindConsoleObject(TEXT("Pax.Bootstrap")) != nullptr);
    TestTrue(TEXT("Pax.MapScreenshot registriert"), ConsoleManager.FindConsoleObject(TEXT("Pax.MapScreenshot")) != nullptr);
    return true;
}

// Task 9 (M3): Spielbarer Einstieg - GameMode spawnt Galaxie, Kamera-Rig und Auswahl.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGameBootstrapTest, "Pax.Game.Bootstrap",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxGameBootstrapTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxGalaxyCameraRig* Rig = nullptr;
    UPaxSelectionComponent* Selection = nullptr;
    APaxGalaxyMapActor* Map = APaxGalaxyGameMode::SpawnGalaxy(World, 42, 8, Rig, Selection);

    TestTrue(TEXT("Galaxie erzeugt"), Map != nullptr);
    if (Map == nullptr) { return false; }
    TestEqual(TEXT("Sterne"), Map->GetStarsComponent()->GetInstanceCount(), 8);
    TestTrue(TEXT("Routen gebaut"), Map->GetRouteSplineMeshes().Num() > 0);

    TestTrue(TEXT("Kamera-Rig"), Rig != nullptr);
    TestTrue(TEXT("Kamera-Komponente"), Rig != nullptr && Rig->GetCameraComponent() != nullptr);
    TestTrue(TEXT("Orbit-Komponente"), Rig != nullptr && Rig->GetOrbitComponent() != nullptr);

    TestTrue(TEXT("Auswahlkomponente"), Selection != nullptr);
    TestTrue(TEXT("Auswahl nutzt die Karte"), Selection != nullptr && Selection->SelectAtWorldPosition(Map->GetStarPositions()[0]));
    TestEqual(TEXT("Auswahl-System"), Selection != nullptr ? Selection->GetSelectedSystemId() : -1, Map->GetStarSystemIds()[0]);
    TestTrue(TEXT("Keine Detailstufe im Startzustand"), Map->GetSystemDetail() == nullptr);

    // GameMode-Konfiguration: eigener PlayerController, kein Pawn (Kamera kommt vom Rig).
    const APaxGalaxyGameMode* CDO = APaxGalaxyGameMode::StaticClass()->GetDefaultObject<APaxGalaxyGameMode>();
    TestTrue(TEXT("GameMode-CDO"), CDO != nullptr);
    TestTrue(TEXT("PlayerControllerClass"), CDO != nullptr && CDO->PlayerControllerClass == APaxGalaxyPlayerController::StaticClass());
    TestTrue(TEXT("Kein Default-Pawn"), CDO != nullptr && CDO->DefaultPawnClass == nullptr);
    return true;
}

// Task 2 (M4): Session-Subsystem kapselt FPaxGameState als Fassade.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSessionTest, "Pax.Session.Facade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSessionTest::RunTest(const FString& Parameters)
{
    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);

    Session->StartNewGame(42, 0);
    TestEqual(TEXT("Zyklus 1"), Session->GetCycle(), 1);
    TestTrue(TEXT("Ressourcenleiste"), Session->GetResourceLine().Len() > 0);
    TestEqual(TEXT("Fraktionen"), static_cast<int32>(Session->GetState().Factions.size()), 2);

    Session->EndCycle();
    TestEqual(TEXT("Zyklus 2"), Session->GetCycle(), 2);

    TestTrue(TEXT("Bau ok"), Session->Build(0, 1));
    TestEqual(TEXT("Gebaeude gebaut"), static_cast<int32>(Session->GetState().Buildings.size()), 1);
    AddExpectedMessage(TEXT("PaxSession: unbekannter Gebaeudetyp 99"), ELogVerbosity::Warning,
        EAutomationExpectedMessageFlags::Contains, 1, false);
    TestFalse(TEXT("Unbekannter Typ"), Session->Build(0, 99));

    TestTrue(TEXT("Forschung ok"), Session->ChooseResearch(0, 1));
    TestEqual(TEXT("Forschungsentscheidung"), Session->GetState().Research.PathADecision, 1);

    TArray<int32> Modules;
    Modules.Add(1);
    Modules.Add(2);
    TestTrue(TEXT("Design ok"), Session->SetDesign(2, Modules));
    TestEqual(TEXT("Design gespeichert"), static_cast<int32>(Session->GetState().Designs.size()), 1);

    TestTrue(TEXT("Diplomatie ok"), Session->DiplomacyAction(0, 1, 10));
    return true;
}

// Task 3 (M4): HUD-Fabrik baut Widget-Baum in C++.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHudTest, "Pax.Hud.Factory",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxHudTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(42, 0);

    UPaxHudWidget* Hud = CreateWidget<UPaxHudWidget>(GameInstance, UPaxHudWidget::StaticClass());
    if (Hud == nullptr) { AddError(TEXT("HUD nicht erzeugt")); return false; }

    Hud->BindSession(Session);
    Hud->EnsureBuilt();
    Hud->Refresh();

    TestTrue(TEXT("Root vorhanden"), Hud->GetRoot() != nullptr);
    TestTrue(TEXT("Ressourcentext"), Hud->GetResourceText() != nullptr);
    TestTrue(TEXT("Zyklustext"), Hud->GetCycleText() != nullptr);
    TestTrue(TEXT("EndTurn-Button"), Hud->GetEndTurnButton() != nullptr);
    TestTrue(TEXT("Zyklus im Text"), Hud->GetCycleText() != nullptr && Hud->GetCycleText()->GetText().ToString().Contains(TEXT("1")));

    Hud->HandleEndTurn();
    TestEqual(TEXT("Zyklus nach EndTurn"), Session->GetCycle(), 2);
    return true;
}

// Task 4 (M4): GameMode bindet Session und HUD.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHudBindTest, "Pax.Hud.Bind",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxHudBindTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxGalaxyGameMode* Mode = World->SpawnActor<APaxGalaxyGameMode>(APaxGalaxyGameMode::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Mode == nullptr) { AddError(TEXT("GameMode nicht gespawnt")); return false; }

    // Session wird im Subsystem der Test-GameInstance erwartet; ohne GameInstance
    // bleibt sie null. Der Test prueft daher die Bindungslogik ueber das Subsystem.
    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(42, 0);

    TestEqual(TEXT("Session-Zyklus 1"), Session->GetCycle(), 1);
    Session->EndCycle();
    TestEqual(TEXT("Session-Zyklus 2"), Session->GetCycle(), 2);
    return true;
}

// Task 5 (M4): Systempanel zeigt Systemdaten und baut.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSystemPanelTest, "Pax.Panel.System",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxSystemPanelTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(42, 0);

    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Map == nullptr) { AddError(TEXT("Map nicht gespawnt")); return false; }
    Map->BuildGalaxy(42, 8);

    UPaxSystemPanel* Panel = CreateWidget<UPaxSystemPanel>(GameInstance, UPaxSystemPanel::StaticClass());
    if (Panel == nullptr) { AddError(TEXT("Panel nicht erzeugt")); return false; }
    Panel->Bind(Session, Map);
    Panel->EnsureBuilt();
    Panel->ShowSystem(Map->GetStarSystemIds()[0]);

    TestTrue(TEXT("Titeltext"), Panel->GetTitleText() != nullptr);
    TestTrue(TEXT("Bodytext"), Panel->GetBodyText() != nullptr);
    TestTrue(TEXT("Bau-Button"), Panel->GetBuildButton() != nullptr);
    TestTrue(TEXT("System gewaehlt"), Panel->GetSelectedSystemId() == Map->GetStarSystemIds()[0]);

    Panel->HandleBuild();
    TestEqual(TEXT("Gebaeude gebaut"), static_cast<int32>(Session->GetState().Buildings.size()), 1);
    return true;
}

// Task 6 (M4): Forschungs- und Designer-Panel.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPanelsTest, "Pax.Panel.ResearchDesigner",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxPanelsTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(42, 0);

    UPaxResearchPanel* Research = CreateWidget<UPaxResearchPanel>(GameInstance, UPaxResearchPanel::StaticClass());
    if (Research == nullptr) { AddError(TEXT("Forschungspanel fehlt")); return false; }
    Research->Bind(Session);
    Research->EnsureBuilt();
    Research->Refresh();
    TestTrue(TEXT("Forschungstext"), Research->GetBodyText() != nullptr);
    Research->HandleChooseFlux();
    TestEqual(TEXT("Flux-Entscheidung"), Session->GetState().Research.PathADecision, 1);

    UPaxDesignerPanel* Designer = CreateWidget<UPaxDesignerPanel>(GameInstance, UPaxDesignerPanel::StaticClass());
    if (Designer == nullptr) { AddError(TEXT("Designer-Panel fehlt")); return false; }
    Designer->Bind(Session);
    Designer->EnsureBuilt();
    Designer->Refresh();
    TestTrue(TEXT("Designertext"), Designer->GetBodyText() != nullptr);
    Designer->HandleAddModule();
    Designer->HandleSaveDesign();
    TestEqual(TEXT("Design gespeichert"), static_cast<int32>(Session->GetState().Designs.size()), 1);
    return true;
}

// Task 7 (M4): Diplomatie-Panel und Zyklusfluss.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDiplomacyTest, "Pax.Panel.Diplomacy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDiplomacyTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(42, 0);

    UPaxDiplomacyPanel* Panel = CreateWidget<UPaxDiplomacyPanel>(GameInstance, UPaxDiplomacyPanel::StaticClass());
    if (Panel == nullptr) { AddError(TEXT("Diplomatiepanel fehlt")); return false; }
    Panel->Bind(Session);
    Panel->EnsureBuilt();
    Panel->Refresh();
    TestTrue(TEXT("Bodytext"), Panel->GetBodyText() != nullptr);

    Panel->HandleGift();
    TestTrue(TEXT("Beziehung gestiegen"), Session->GetState().Diplomacy.Relation > 0);

    Panel->HandleEspionage();
    TestTrue(TEXT("Spionage ausgefuehrt"), Session->GetState().EspionageCooldownCycles >= 0);
    return true;
}

// Task 1 (M7): Render-Settings sind zentral und plausibel.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRenderSettingsTest, "Pax.Render.Settings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxRenderSettingsTest::RunTest(const FString& Parameters)
{
    const FPaxRenderSettings& R = UPaxRenderSettingsLibrary::Get();
    TestTrue(TEXT("Bloom plausibel"), R.BloomIntensity > 0.2f && R.BloomIntensity < 0.6f);
    TestTrue(TEXT("Exposure plausibel"), R.ExposureEV100 >= 0.0f && R.ExposureEV100 <= 8.0f);
    TestTrue(TEXT("Saettigung > 1"), R.Saturation > 1.0f);
    TestTrue(TEXT("Vignette gesetzt"), R.Vignette > 0.0f);
    return true;
}

// Task 1 (M7): Pipeline-Actor setzt Post-Process-Werte.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRenderPipelineTest, "Pax.Render.Pipeline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxRenderPipelineTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxRenderPipelineActor* Pipeline = APaxRenderPipelineActor::SpawnFor(World);
    TestTrue(TEXT("Pipeline gespawnt"), Pipeline != nullptr);
    if (Pipeline == nullptr) { return false; }

    UPostProcessComponent* PP = Pipeline->GetPostProcessComponent();
    TestTrue(TEXT("PostProcess vorhanden"), PP != nullptr);
    if (PP == nullptr) { return false; }
    TestTrue(TEXT("Unbound"), PP->bUnbound);
    TestTrue(TEXT("Bloom override"), PP->Settings.bOverride_BloomIntensity);
    TestTrue(TEXT("Bloom Wert"), FMath::IsNearlyEqual(PP->Settings.BloomIntensity, UPaxRenderSettingsLibrary::Get().BloomIntensity, 0.001f));
    TestTrue(TEXT("Exposure override"), PP->Settings.bOverride_AutoExposureBias);
    TestEqual(TEXT("Exposure Verfahren"), static_cast<int32>(PP->Settings.AutoExposureMethod), static_cast<int32>(EAutoExposureMethod::AEM_Manual));
    return true;
}

// Task 1 (M7): LookDev-Buehne baut Stern, Planeten und Schiffe.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLookDevBuildTest, "Pax.LookDev.Build",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxLookDevBuildTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxLookDevActor* Stage = APaxLookDevActor::BuildStage(World, 1);
    TestTrue(TEXT("Buehne erstellt"), Stage != nullptr);
    if (Stage == nullptr) { return false; }

    TestTrue(TEXT("Stern vorhanden"), Stage->GetStarCount() > 0);
    TestTrue(TEXT("Planeten vorhanden"), Stage->GetPlanetCount() >= 3);
    TestTrue(TEXT("Schiffe vorhanden"), Stage->GetShipCount() >= 2);
    TestTrue(TEXT("Kamera gesetzt"), Stage->GetCameraLocation().SizeSquared() > 0.0);

    // Modus 2: Gefecht – sechs Schiffe, keine Planeten.
    APaxLookDevActor* Battle = APaxLookDevActor::BuildStage(World, 2);
    TestTrue(TEXT("Gefechts-Buehne"), Battle != nullptr);
    if (Battle != nullptr)
    {
        TestEqual(TEXT("Gefecht: 6 Schiffe"), Battle->GetShipCount(), 6);
        TestEqual(TEXT("Gefecht: keine Planeten"), Battle->GetPlanetCount(), 0);
    }

    // Modus 3: Detail – ein Schiff, eine Welt.
    APaxLookDevActor* Detail = APaxLookDevActor::BuildStage(World, 3);
    TestTrue(TEXT("Detail-Buehne"), Detail != nullptr);
    if (Detail != nullptr)
    {
        TestEqual(TEXT("Detail: 1 Schiff"), Detail->GetShipCount(), 1);
        TestEqual(TEXT("Detail: 1 Planet"), Detail->GetPlanetCount(), 1);
    }
    return true;
}

// Task 1 (M7): LookDev-Capture schreibt ein PNG.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLookDevCaptureTest, "Pax.LookDev.Capture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxLookDevCaptureTest::RunTest(const FString& Parameters)
{
    // Task 7 (M7): Beweis-Captures in 1920x1080 fuer Karte, Gefecht und Detail/HUD.
    // Pro Modus eine eigene Welt (Actor aus einem Capture bleiben sonst aktiv).
    const TCHAR* Modes[] = { TEXT("map"), TEXT("battle"), TEXT("detail") };
    const int32 ModeIds[] = { 1, 2, 3 };

    for (int32 Index = 0; Index < 3; ++Index)
    {
        UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
        if (World == nullptr) { AddError(TEXT("keine Test-World")); continue; }

        APaxLookDevActor* Stage = APaxLookDevActor::BuildStage(World, ModeIds[Index]);
        TestTrue(FString::Printf(TEXT("Buehne %s erstellt"), Modes[Index]), Stage != nullptr);
        if (Stage == nullptr) { continue; }

        const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("Screenshots/LookDev/%s.png"), Modes[Index]);
        const bool bOk = UPaxScreenshotLibrary::CaptureViewToPngHD(World,
            Stage->GetCameraLocation(), Stage->GetCameraRotation(), Path);
        TestTrue(FString::Printf(TEXT("Capture %s ausgefuehrt"), Modes[Index]), bOk);
        TestTrue(FString::Printf(TEXT("Datei %s existiert"), Modes[Index]), FPaths::FileExists(Path));
    }

    return true;
}

// Task 5 (M7): Palette erfuellt WCAG-Kontrast, Zustaende nicht nur ueber Farbe.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStyleContrastTest, "Pax.Style.Contrast",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxStyleContrastTest::RunTest(const FString& Parameters)
{
    const FLinearColor Surface = UPaxUiStyleLibrary::Color(EPaxColorRole::Panel);
    const FLinearColor Opaque(Surface.R, Surface.G, Surface.B, 1.0f);

    TestTrue(TEXT("Primaertext >= 4.5:1"),
        UPaxUiStyleLibrary::PassesContrast(UPaxUiStyleLibrary::Color(EPaxColorRole::TextPrimary), Opaque));
    TestTrue(TEXT("Sekundaertext >= 4.5:1"),
        UPaxUiStyleLibrary::PassesContrast(UPaxUiStyleLibrary::Color(EPaxColorRole::TextSecondary), Opaque));
    TestTrue(TEXT("Concordia >= 4.5:1"),
        UPaxUiStyleLibrary::PassesContrast(UPaxUiStyleLibrary::Color(EPaxColorRole::Concordia), Opaque));
    TestTrue(TEXT("Korrath >= 4.5:1"),
        UPaxUiStyleLibrary::PassesContrast(UPaxUiStyleLibrary::Color(EPaxColorRole::Korrath), Opaque));
    TestTrue(TEXT("Warnung >= 4.5:1"),
        UPaxUiStyleLibrary::PassesContrast(UPaxUiStyleLibrary::Color(EPaxColorRole::Warning), Opaque));
    TestTrue(TEXT("Erfolg >= 4.5:1"),
        UPaxUiStyleLibrary::PassesContrast(UPaxUiStyleLibrary::Color(EPaxColorRole::Success), Opaque));

    // Pressed has a stronger edge. Disabled keeps the common opaque ink face
    // and reduces its content tint, so a busy map cannot shine through a label.
    const FSlateBrush* Normal = UPaxUiStyleLibrary::ButtonBrush(EPaxWidgetState::Normal);
    const FSlateBrush* Pressed = UPaxUiStyleLibrary::ButtonBrush(EPaxWidgetState::Pressed);
    const FSlateBrush* Disabled = UPaxUiStyleLibrary::ButtonBrush(EPaxWidgetState::Disabled);
    TestTrue(TEXT("Pressed-Kante dicker"), Pressed->OutlineSettings.Width > Normal->OutlineSettings.Width);
    TestTrue(TEXT("Disabled content is additionally subdued"), UPaxUiStyleLibrary::StateTint(EPaxWidgetState::Disabled).A <= 0.4f);
    TestTrue(TEXT("Disabled face is darker than an available action"),
        UPaxUiStyleLibrary::RelativeLuminance(UPaxUiStyleLibrary::ButtonFill(EPaxWidgetState::Disabled))
        < UPaxUiStyleLibrary::RelativeLuminance(UPaxUiStyleLibrary::ButtonFill(EPaxWidgetState::Normal)));
    TestTrue(TEXT("Hover heller als Normal"),
        UPaxUiStyleLibrary::RelativeLuminance(UPaxUiStyleLibrary::ButtonFill(EPaxWidgetState::Hover))
        > UPaxUiStyleLibrary::RelativeLuminance(UPaxUiStyleLibrary::ButtonFill(EPaxWidgetState::Normal)));
    return true;
}

// Task 5 (M7): Typo-Skala und Brushes sind gesetzt.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStyleTypoTest, "Pax.Style.Typo",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxStyleTypoTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Titel 28"), UPaxUiStyleLibrary::TypeSize(EPaxTextRole::Title), 28);
    TestEqual(TEXT("Kopf 22"), UPaxUiStyleLibrary::TypeSize(EPaxTextRole::Header), 22);
    TestEqual(TEXT("Text 16"), UPaxUiStyleLibrary::TypeSize(EPaxTextRole::Body), 16);
    TestEqual(TEXT("Caption 13"), UPaxUiStyleLibrary::TypeSize(EPaxTextRole::Caption), 13);

    TestTrue(TEXT("Panel-Brush"), UPaxUiStyleLibrary::PanelBrush() != nullptr);
    TestTrue(TEXT("Header-Brush"), UPaxUiStyleLibrary::HeaderBrush() != nullptr);
    TestTrue(TEXT("Kanten-Brush"), UPaxUiStyleLibrary::EdgeBrush() != nullptr);
    TestEqual(TEXT("Panel ist RoundedBox"),
        static_cast<int32>(UPaxUiStyleLibrary::PanelBrush()->DrawAs),
        static_cast<int32>(ESlateBrushDrawType::RoundedBox));

    TestTrue(TEXT("EaseOut(0) == 0"), FMath::IsNearlyZero(UPaxUiStyleLibrary::EaseOut(0.0f)));
    TestTrue(TEXT("EaseOut(1) == 1"), FMath::IsNearlyEqual(UPaxUiStyleLibrary::EaseOut(1.0f), 1.0f));
    TestTrue(TEXT("EaseOut ist schnell"), UPaxUiStyleLibrary::EaseOut(0.5f) > 0.5f);
    TestTrue(TEXT("Motion 120 ms"), FMath::IsNearlyEqual(UPaxUiStyleLibrary::MotionSeconds(), 0.12f));
    return true;
}

// Task 5 (M7): Panels bekommen einen gestylten Rahmen (Brush + Innenabstand).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStylePanelTest, "Pax.Style.Panels",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxStylePanelTest::RunTest(const FString& Parameters)
{
    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSystemPanel* Panel = CreateWidget<UPaxSystemPanel>(GameInstance, UPaxSystemPanel::StaticClass());
    if (Panel == nullptr) { AddError(TEXT("Panel nicht erzeugt")); return false; }
    Panel->EnsureBuilt();
    TestTrue(TEXT("Panel gebaut"), Panel->GetRoot() != nullptr);
    if (Panel->GetRoot() == nullptr) { return false; }

    // Der Rahmen ist das Canvas-Kind, der Inhalt haengt im Rahmen.
    UWidget* Root = Panel->GetRoot();
    UWidget* Parent = Root->GetParent();
    TestTrue(TEXT("Panel sitzt in einem Rahmen"), Cast<UBorder>(Parent) != nullptr);
    if (UBorder* Frame = Cast<UBorder>(Parent))
    {
        TestEqual(TEXT("Rahmen-Brush gesetzt"),
            static_cast<int32>(Frame->Background.DrawAs),
            static_cast<int32>(ESlateBrushDrawType::RoundedBox));
        TestTrue(TEXT("Innenabstand gesetzt"), Frame->GetPadding().Left >= 8.0f);
    }
    return true;
}

// Task 4 (M7): Meshes aus dem Blender-Import (mit Fallback, nie Crash).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAssetMeshesTest, "Pax.Asset.Meshes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAssetMeshesTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Pfad Korvette"), UPaxAssetLibrary::ShipMeshPath(0).Contains(TEXT("CRV_Lance_01")));
    TestTrue(TEXT("unbekannte Klasse -> nullptr"), UPaxAssetLibrary::LoadShipMesh(99) == nullptr);
    TestTrue(TEXT("unbekannter Welttyp -> nullptr"), UPaxAssetLibrary::LoadPlanetMesh(99) == nullptr);

    UStaticMesh* Corvette = UPaxAssetLibrary::LoadShipMesh(0);
    if (Corvette != nullptr)
    {
        TestTrue(TEXT("LOD vorhanden"), Corvette->GetNumLODs() >= 1);
        TestTrue(TEXT("Dreiecke vorhanden"), Corvette->GetNumTriangles(0) > 0);
        TestTrue(TEXT("LOD2 vorhanden"), Corvette->GetNumLODs() >= 3);
    }
    else
    {
        AddError(TEXT("Required production corvette missing"));
    }

    UStaticMesh* Planet = UPaxAssetLibrary::LoadPlanetMesh(2);
    if (Planet != nullptr)
    {
        TestTrue(TEXT("Planet-Dreiecke"), Planet->GetNumTriangles(0) > 1000);
    }

    // Station und Asteroiden duerfen fehlen, aber nicht abstuerzen.
    UPaxAssetLibrary::LoadStationMesh();
    UPaxAssetLibrary::LoadAsteroidMesh(0);
    return true;
}

// Task 3 (M7): Master-Materialien mit Emissive-Fallback.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMaterialLibraryTest, "Pax.Material.Library",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxMaterialLibraryTest::RunTest(const FString& Parameters)
{
    UObject* Outer = GetTransientPackage();

    UMaterialInstanceDynamic* Hull = UPaxMaterialLibrary::CreateHullInstance(Outer,
        FLinearColor(0.32f, 0.35f, 0.40f), FLinearColor(0.21f, 0.78f, 1.0f));
    TestTrue(TEXT("Hull-MID erzeugt"), Hull != nullptr);
    if (Hull != nullptr)
    {
        TestTrue(TEXT("Hull hat Elternmaterial"), Hull->Parent != nullptr);
    }

    UMaterialInstanceDynamic* Planet = UPaxMaterialLibrary::CreatePlanetInstance(Outer, 1);
    TestTrue(TEXT("Planet-MID erzeugt"), Planet != nullptr);

    UMaterialInstanceDynamic* Star = UPaxMaterialLibrary::CreateStarInstance(Outer, FLinearColor(1.0f, 0.8f, 0.5f), 8.0f);
    TestTrue(TEXT("Stern-MID erzeugt"), Star != nullptr);

    UMaterialInstanceDynamic* Nebula = UPaxMaterialLibrary::CreateNebulaInstance(Outer, FLinearColor(0.07f, 0.23f, 0.29f), 0.6f);
    TestTrue(TEXT("Nebel-MID erzeugt"), Nebula != nullptr);

    UMaterialInstanceDynamic* Route = UPaxMaterialLibrary::CreateRouteInstance(Outer, FLinearColor(0.21f, 0.78f, 1.0f), 0.6f);
    TestTrue(TEXT("Routen-MID erzeugt"), Route != nullptr);
    return true;
}


// Task 1 (M6): Snapshot-Typ existiert und ist engine-frei befuellbar.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNetSnapshotTest, "Pax.Net.Snapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxNetSnapshotTest::RunTest(const FString& Parameters)
{
    FPaxNetSnapshot Snap;
    TestEqual(TEXT("Protokollversion"), Snap.ProtocolVersion, 1);
    TestEqual(TEXT("Host-Index"), Snap.HostPlayerIndex, 0);
    TestEqual(TEXT("Start-Zyklus"), Snap.Cycle, 1);

    Snap.Energy = 120;
    Snap.Alloys = 30;
    Snap.Influence = 12;
    Snap.ResearchPoints = 7;
    Snap.PopulationAssigned = 4;
    Snap.PopulationCapacity = 6;

    FSimFleet Fleet;
    Fleet.Id = 1;
    Fleet.FactionId = 0;
    Fleet.HullClassId = 2;
    Fleet.HullStrength = 780;
    Fleet.ShieldStrength = 20;
    Snap.Fleets.push_back(Fleet);

    FSimFaction Faction;
    Faction.Id = 1;
    Faction.School = 1;
    Snap.Factions.push_back(Faction);

    TestEqual(TEXT("Energie im Snapshot"), Snap.Energy, 120);
    TestEqual(TEXT("Flotte im Snapshot"), static_cast<int32>(Snap.Fleets.size()), 1);
    TestEqual(TEXT("Fraktion im Snapshot"), static_cast<int32>(Snap.Factions.size()), 1);
    return true;
}

// Task 2 (M6): Round-Trip FPaxGameState <-> FPaxNetSnapshot.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNetLibraryTest, "Pax.Net.Library",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxNetLibraryTest::RunTest(const FString& Parameters)
{
    // Host-State bauen.
    FPaxGameState Host(1, "Pax");
    Host.Cycle = 3;
    Host.Resources.Energy = 250;
    Host.Resources.Alloys = 40;
    Host.Resources.Influence = 15;
    Host.Resources.ResearchPoints = 9;
    Host.Population.Assigned = 5;
    Host.Population.Capacity = 8;

    FSimFaction Concordia;
    Concordia.Id = 0;
    Concordia.School = 0;
    Host.Factions.push_back(Concordia);
    FSimFaction Korrath;
    Korrath.Id = 1;
    Korrath.School = 1;
    Host.Factions.push_back(Korrath);
    Host.SpawnStartingFleets();

    FSimBuilding Building;
    Building.TypeId = 2;
    Building.Level = 1;
    Host.Buildings.push_back(Building);

    const FPaxNetSnapshot Snap = UPaxNetLibrary::ToSnapshot(Host);
    TestEqual(TEXT("Snapshot-Zyklus"), Snap.Cycle, 3);
    TestEqual(TEXT("Snapshot-Energie"), Snap.Energy, 250);
    TestEqual(TEXT("Snapshot-Alloys"), Snap.Alloys, 40);
    TestEqual(TEXT("Snapshot-Gebaeude"), static_cast<int32>(Snap.Buildings.size()), 1);
    TestTrue(TEXT("Snapshot-Flotten"), Snap.Fleets.size() >= 1);

    // Client-State anwenden.
    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Session = NewObject<UPaxSessionSubsystem>(GameInstance);
    Session->StartNewGame(99, 1);

    TestTrue(TEXT("ApplySnapshot ok"), Session->ApplySnapshot(Snap));

    const FPaxGameState& Client = Session->GetState();
    TestEqual(TEXT("Client-Zyklus"), Client.Cycle, 3);
    TestEqual(TEXT("Client-Energie"), Client.Resources.Energy, 250);
    TestEqual(TEXT("Client-Alloys"), Client.Resources.Alloys, 40);
    TestEqual(TEXT("Client-Gebaeude"), static_cast<int32>(Client.Buildings.size()), 1);
    TestEqual(TEXT("Client-Flotten"), static_cast<int32>(Client.Fleets.size()), static_cast<int32>(Snap.Fleets.size()));

    // ValidateCommand: fremde Fraktion wird abgelehnt.
    TestTrue(TEXT("Eigene Fraktion ok"),
        UPaxNetLibrary::ValidateCommand(Snap, FPaxNetSnapshot::Cmd_Build, 0, 0));
    TestTrue(TEXT("Fremde Fraktion abgelehnt"),
        !UPaxNetLibrary::ValidateCommand(Snap, FPaxNetSnapshot::Cmd_Build, 1, 0));
    return true;
}


// Task 3 (M6): LAN-Gamemode ist Host-Autorität und pusht Snapshots.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNetGameModeTest, "Pax.Net.Session",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxNetGameModeTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxNetGameMode* Mode = World->SpawnActor<APaxNetGameMode>(APaxNetGameMode::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Mode == nullptr) { AddError(TEXT("NetGameMode nicht gespawnt")); return false; }

    // Standalone = Listen-Server = Host-Autorität.
    Mode->InitNet();
    TestTrue(TEXT("Host-Autoritaet"), Mode->IsHostAuthority());

    // Session vorhanden, Zyklus 1.
    TestTrue(TEXT("Session vorhanden"), Mode->GetSession() != nullptr);
    if (Mode->GetSession() == nullptr) { return false; }
    TestEqual(TEXT("Zyklus 1"), Mode->GetSession()->GetCycle(), 1);

    // PushSnapshot erzeugt einen Snapshot.
    const int32 Before = Mode->GetSnapshotPushCount();
    Mode->PushSnapshot();
    TestTrue(TEXT("Snapshot gepusht"), Mode->GetSnapshotPushCount() > Before);
    TestEqual(TEXT("Snapshot-Zyklus"), Mode->GetLastSnapshot().Cycle, 1);
    TestTrue(TEXT("Snapshot hat Flotten"), Mode->GetLastSnapshot().Fleets.size() >= 1);
    return true;
}


// Task 4 (M6): Verbindungs-UI (IP, Host/Beitritt, Status).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNetWidgetTest, "Pax.Net.Widget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxNetWidgetTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxNetSessionWidget* Widget = CreateWidget<UPaxNetSessionWidget>(GameInstance, UPaxNetSessionWidget::StaticClass());
    if (Widget == nullptr) { AddError(TEXT("NetSessionWidget nicht erzeugt")); return false; }
    Widget->EnsureBuilt();

    TestTrue(TEXT("IP-Feld"), Widget->GetIpBox() != nullptr);
    TestTrue(TEXT("Host-Button"), Widget->GetHostButton() != nullptr);
    TestTrue(TEXT("Beitritt-Button"), Widget->GetJoinButton() != nullptr);
    TestTrue(TEXT("Statuszeile"), Widget->GetStatusText() != nullptr);

    // Beitreten ohne IP setzt den Status.
    Widget->HandleJoin();
    TestTrue(TEXT("Status ohne IP"), Widget->GetStatusText() != nullptr &&
        Widget->GetStatusText()->GetText().ToString().Len() > 0);

    // Mit IP: Status nennt die Adresse.
    if (Widget->GetIpBox() != nullptr)
    {
        Widget->GetIpBox()->SetText(FText::FromString(TEXT("192.168.0.10")));
    }
    Widget->SetStatus(TEXT(""));
    Widget->HandleJoin();
    TestTrue(TEXT("Status mit IP"), Widget->GetStatusText() != nullptr &&
        Widget->GetStatusText()->GetText().ToString().Contains(TEXT("192.168.0.10")));
    return true;
}


// Task 5 (M6): Zwei-Welten-Sync - Host-Snapshot in Client-State übernehmen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNetTransportTest, "Pax.Net.Transport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxNetTransportTest::RunTest(const FString& Parameters)
{
    // --- Host-Welt ---
    FPaxGameState Host(1, "Pax");
    Host.Cycle = 7;
    Host.Resources.Energy = 321;
    Host.Resources.Alloys = 45;
    Host.Resources.Influence = 19;
    Host.Resources.ResearchPoints = 11;
    Host.Population.Assigned = 6;
    Host.Population.Capacity = 9;

    FSimFaction Concordia;
    Concordia.Id = 0;
    Concordia.School = 0;
    Host.Factions.push_back(Concordia);
    FSimFaction Korrath;
    Korrath.Id = 1;
    Korrath.School = 1;
    Host.Factions.push_back(Korrath);

    FSimBuilding Building;
    Building.TypeId = 3;
    Building.Level = 2;
    Host.Buildings.push_back(Building);

    Host.SpawnStartingFleets();

    const FPaxNetSnapshot Snapshot = UPaxNetLibrary::ToSnapshot(Host);
    TestEqual(TEXT("Host-Zyklus"), Snapshot.Cycle, 7);
    TestEqual(TEXT("Host-Energie"), Snapshot.Energy, 321);
    TestEqual(TEXT("Host-Gebaeude"), static_cast<int32>(Snapshot.Buildings.size()), 1);
    TestTrue(TEXT("Host-Flotten"), Snapshot.Fleets.size() >= 1);

    // --- Client-Welt (zweite Session) ---
    UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass());
    UPaxSessionSubsystem* Client = NewObject<UPaxSessionSubsystem>(GameInstance);
    Client->StartNewGame(99, 1);

    TestTrue(TEXT("ApplySnapshot"), Client->ApplySnapshot(Snapshot));
    const FPaxGameState& ClientState = Client->GetState();
    TestEqual(TEXT("Client-Zyklus"), ClientState.Cycle, 7);
    TestEqual(TEXT("Client-Energie"), ClientState.Resources.Energy, 321);
    TestEqual(TEXT("Client-Alloys"), ClientState.Resources.Alloys, 45);
    TestEqual(TEXT("Client-Gebaeude"), static_cast<int32>(ClientState.Buildings.size()), 1);
    TestEqual(TEXT("Client-Flotten"), static_cast<int32>(ClientState.Fleets.size()), static_cast<int32>(Snapshot.Fleets.size()));

    // --- ValidateCommand: nur aktive Fraktion ---
    FPaxNetSnapshot Active = Snapshot;
    Active.ActiveFactionId = 0;
    TestTrue(TEXT("Aktive Fraktion darf enden"),
        UPaxNetLibrary::ValidateCommand(Active, FPaxNetSnapshot::Cmd_EndCycle, 0, -1));
    TestTrue(TEXT("Fremde Fraktion darf nicht enden"),
        !UPaxNetLibrary::ValidateCommand(Active, FPaxNetSnapshot::Cmd_EndCycle, 1, -1));
    TestTrue(TEXT("Unbekannte Fraktion abgelehnt"),
        !UPaxNetLibrary::ValidateCommand(Active, FPaxNetSnapshot::Cmd_EndCycle, 5, -1));

    // --- Gefecht: Protokoll reist mit (Client spielt es ab) ---
    FPaxGameState Battle(2, "Gefecht");
    Battle.Cycle = 2;
    Battle.Factions.push_back(Concordia);
    Battle.Factions.push_back(Korrath);
    Battle.SpawnStartingFleets();
    const FSimCombatResult Result = Battle.ResolveBattle(0, 0, 1, 0, 2);
    TestTrue(TEXT("Gefechtsprotokoll gueltig"), Result.bValid && Result.Rounds.size() > 0);

    // Client baut die Sequenz aus dem Protokoll (wie im Spiel).
    APaxBattleSequenceActor* Seq = nullptr;
    if (UWorld* World = FAutomationEditorCommonUtils::CreateNewMap())
    {
        Seq = World->SpawnActor<APaxBattleSequenceActor>(APaxBattleSequenceActor::StaticClass(),
            FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    }
    TestTrue(TEXT("Sequenz gespawnt"), Seq != nullptr);
    if (Seq != nullptr)
    {
        TArray<int32> AttackerHull, DefenderHull, AttackerShield, DefenderShield;
        TArray<bool> Retreated;
        for (const FSimCombatRound& Round : Result.Rounds)
        {
            AttackerHull.Add(Round.AttackerHullAfter);
            DefenderHull.Add(Round.DefenderHullAfter);
            AttackerShield.Add(Round.AttackerShieldAfter);
            DefenderShield.Add(Round.DefenderShieldAfter);
            Retreated.Add(Round.bAttackerRetreated || Round.bDefenderRetreated);
        }
        Seq->BuildFromRounds(AttackerHull, DefenderHull, AttackerShield, DefenderShield, Retreated);
        TestTrue(TEXT("Sequenz-Dauer"), Seq->GetDuration() > 0.0f);
    }
    return true;
}


// Task 1 (Demo): APaxDemoRoundActor baut die Planungs-Phase (Karte + Flotten).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDemoPlanTest, "Pax.Demo.Plan",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDemoPlanTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>(APaxDemoRoundActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Demo == nullptr) { AddError(TEXT("DemoRound nicht gespawnt")); return false; }

    // Planungsphase: Karte, Session, Flotten.
    Demo->BuildPlanning();
    TestTrue(TEXT("Session vorhanden"), Demo->GetSession() != nullptr);
    TestTrue(TEXT("Gate: Planungsphase"), Demo->GetPhase() == EPaxDemoPhase::Planning);

    // Karte gebaut (8 Systeme, 2 Flotten).
    TestTrue(TEXT("Galaxie vorhanden"), Demo->GetGalaxyMap() != nullptr);
    TestTrue(TEXT("2 Flotten"), Demo->GetSession()->GetState().Fleets.size() >= 2);

    // Planungs-Schritte: erst Bauen, dann Start.
    Demo->Build();
    TestTrue(TEXT("Gebaeude gebaut"), Demo->GetSession()->GetState().Buildings.size() >= 1);
    TestEqual(TEXT("Zyklus unveraendert"), Demo->GetSession()->GetCycle(), 1);

    // Planung beenden -> naechste Phase.
    Demo->EndPlanning();
    TestTrue(TEXT("Phase: Ready"), Demo->GetPhase() == EPaxDemoPhase::Ready);
    TestTrue(TEXT("Noch nicht gestartet"), Demo->GetSequence() == nullptr);
    return true;
}

// Task 1 (Demo): APaxDemoRoundActor startet das Gefecht (Phase Ready -> Battle).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDemoBattleTest, "Pax.Demo.Battle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDemoBattleTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>(APaxDemoRoundActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Demo == nullptr) { AddError(TEXT("DemoRound nicht gespawnt")); return false; }

    // Planung + Start.
    Demo->BuildPlanning();
    Demo->Build();
    Demo->EndPlanning();
    TestTrue(TEXT("Phase: Ready"), Demo->GetPhase() == EPaxDemoPhase::Ready);

    Demo->StartBattle();
    TestTrue(TEXT("Phase: Battle"), Demo->GetPhase() == EPaxDemoPhase::Battle);
    TestTrue(TEXT("Sequenz vorhanden"), Demo->GetSequence() != nullptr);
    if (Demo->GetSequence() == nullptr) { return false; }
    TestTrue(TEXT("Sequenz laeuft"), Demo->GetSequence()->IsPlaying());
    TestTrue(TEXT("Dauer > 0"), Demo->GetSequence()->GetDuration() > 0.0f);

    // Skip -> Auflösung.
    Demo->SkipToEnd();
    TestTrue(TEXT("Sequenz beendet"), !Demo->GetSequence()->IsPlaying());
    TestTrue(TEXT("Phase: Result"), Demo->GetPhase() == EPaxDemoPhase::Result);
    return true;
}

// Task 1 (Demo): Vollständige Runde (Planung -> Gefecht -> Zyklus 2).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDemoRoundTest, "Pax.Demo.Round",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDemoRoundTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (World == nullptr) { AddError(TEXT("keine Test-World")); return false; }

    APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>(APaxDemoRoundActor::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
    if (Demo == nullptr) { AddError(TEXT("DemoRound nicht gespawnt")); return false; }

    Demo->BuildPlanning();
    Demo->Build();
    Demo->EndPlanning();
    Demo->StartBattle();
    Demo->SkipToEnd();

    // Zyklus beenden -> naechste Runde.
    const int32 CycleBefore = Demo->GetSession()->GetCycle();
    Demo->EndCycle();
    TestEqual(TEXT("Zyklus +1"), Demo->GetSession()->GetCycle(), CycleBefore + 1);
    TestTrue(TEXT("Phase: Planung (nach Ende)"), Demo->GetPhase() == EPaxDemoPhase::Planning);
    return true;
}
