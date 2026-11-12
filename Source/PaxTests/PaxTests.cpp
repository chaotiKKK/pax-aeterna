#include "PaxTests.h"
#include "Modules/ModuleManager.h"

#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PaxGalaxyMapActor.h"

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
