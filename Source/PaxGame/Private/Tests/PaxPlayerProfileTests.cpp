#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PaxPlayerProfileSubsystem.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Engine/GameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxProfileRoundtrip,"Pax.Survival.Profile.SidegradesAndRoundtrip",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxProfileRoundtrip::RunTest(const FString&)
{
    auto* GameInstance=NewObject<UGameInstance>();
    auto* Profile=NewObject<UPaxPlayerProfileSubsystem>(GameInstance);
    const FString Directory=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Automation/SurvivalProfile"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
    Profile->SetProfilePathForTesting(Directory/TEXT("profile.bin"));
    TestEqual(TEXT("Three starting races"),Profile->GetUnlockedArchetypes().Num(),3);
    TestFalse(TEXT("Locked archetype rejected"),Profile->SetSelectedArchetype(2));
    Profile->RecordSurvivalResult({2,12,22,0,31},4,false);
    TestEqual(TEXT("Only valid sidegrades added"),Profile->GetUnlockedArchetypes().Num(),6);
    TestTrue(TEXT("Select newly unlocked option"),Profile->SetSelectedArchetype(12));
    const auto Encoded=Profile->EncodeProfile();
    auto* Restored=NewObject<UPaxPlayerProfileSubsystem>(GameInstance);
    Restored->SetProfilePathForTesting(Directory/TEXT("profile.bin"));
    TestTrue(TEXT("Disk load succeeds"),Restored->LoadProfile());
    TestEqual(TEXT("Selection persists"),Restored->GetSelectedArchetype(),12);
    TestEqual(TEXT("Milestone persists"),Restored->GetBestCompletedWave(),4);
    TestEqual(TEXT("Run outcome recorded once"),Restored->GetCompletedRuns(),1);
    for(int32 Length:{0,4,32,Encoded.Num()-1})
    {
        TArray<uint8> Truncated=Encoded;Truncated.SetNum(Length);
        TestFalse(TEXT("Truncated profiles rejected"),Restored->DecodeProfile(Truncated));
    }
    TArray<uint8> Corrupt=Encoded;Corrupt[8]^=0x80;
    TestFalse(TEXT("Checksum rejects corruption"),Restored->DecodeProfile(Corrupt));
    TestEqual(TEXT("Rejected payload is transactional"),Restored->GetSelectedArchetype(),12);
    IFileManager::Get().DeleteDirectory(*Directory,false,true);
    return true;
}
#endif
