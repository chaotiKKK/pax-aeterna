#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalMenuWidget.h"

namespace
{
void WriteProfileFixtureWord(TArray<uint8>& Bytes,int32 Offset,uint32 Value)
{
    for(int32 Index=0;Index<4;++Index)
        Bytes[Offset+Index]=static_cast<uint8>(Value>>(8*Index));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalLanAddressSyntax,"Pax.Survival.Menu.LanAddressSyntax",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalLanAddressSyntax::RunTest(const FString&)
{
    for(const TCHAR* Address:{TEXT("localhost"),TEXT("127.0.0.1"),TEXT("192.168.1.20:7777"),TEXT("10.0.0.3:65535")})
    {
        TestTrue(FString::Printf(TEXT("Accept %s"),Address),UPaxSectorSurvivalMenuWidget::IsValidLanAddress(Address));
    }
    for(const TCHAR* Address:{TEXT(""),TEXT("0.0.0.0"),TEXT("224.1.2.3"),TEXT("127.0.0.256"),TEXT("127..0.1"),
        TEXT("127.0.0.1:"),TEXT("127.0.0.1:0"),TEXT("127.0.0.1:65536"),TEXT("127.0.0.1:77?listen"),
        TEXT("127.0.0.1:+77"),TEXT("127.0.0.1:77.4"),TEXT("192.+1.2.3"),TEXT("192.-1.2.3")})
    {
        TestFalse(FString::Printf(TEXT("Reject %s"),Address),UPaxSectorSurvivalMenuWidget::IsValidLanAddress(Address));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalProfileStructure,"Pax.Survival.Profile.StructuralValidity",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalProfileStructure::RunTest(const FString&)
{
    auto* Game=NewObject<UGameInstance>();
    auto* Profile=NewObject<UPaxPlayerProfileSubsystem>(Game);
    const TArray<uint8> Baseline=Profile->EncodeProfile();
    if(!TestEqual(TEXT("Baseline v1 profile layout"),Baseline.Num(),48))return false;

    struct FInvalidWord
    {
        int32 Offset;
        uint32 Value;
        const TCHAR* Description;
    };
    const FInvalidWord Cases[]={
        {4,2,TEXT("Unknown version")},
        {8,2,TEXT("Selection unavailable")},
        {12,25,TEXT("Wave beyond mission length")},
        {20,1,TEXT("More victories than runs")},
        {24,31,TEXT("Too many archetypes")},
        {32,1,TEXT("Duplicate starter")},
        {32,12,TEXT("Mandatory starter absent")},
        {40,4097,TEXT("Too many research entries")},
        {40,1,TEXT("Research count extends into checksum")}
    };
    for(const auto& Case:Cases)
    {
        TArray<uint8> Malformed=Baseline;
        WriteProfileFixtureWord(Malformed,Case.Offset,Case.Value);
        const int32 ChecksumOffset=Malformed.Num()-4;
        WriteProfileFixtureWord(Malformed,ChecksumOffset,FCrc::MemCrc32(Malformed.GetData(),ChecksumOffset));
        TestFalse(Case.Description,Profile->DecodeProfile(Malformed));
        TestTrue(TEXT("Malformed input preserves the entire current profile"),Profile->EncodeProfile()==Baseline);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalProfileSelectionFailure,"Pax.Survival.Profile.SelectionSaveFailure",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalProfileSelectionFailure::RunTest(const FString&)
{
    auto* Game=NewObject<UGameInstance>();
    auto* Profile=NewObject<UPaxPlayerProfileSubsystem>(Game);
    // An empty path forces an early save failure without touching the player's disk profile.
    Profile->SetProfilePathForTesting(FString());
    TestFalse(TEXT("Unavailable profile cannot save selection"),Profile->SetSelectedArchetype(11));
    TestEqual(TEXT("Failed save leaves selected archetype unchanged"),Profile->GetSelectedArchetype(),1);
    TestFalse(TEXT("Retry cannot mistake unsaved selection for a persisted choice"),Profile->SetSelectedArchetype(11));
    return true;
}
#endif
