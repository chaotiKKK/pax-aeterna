#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Misc/Compression.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "PaxCampaignSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalSaveEnvelopeTest,"Pax.Campaign.Physical.SaveAndSnapshotEnvelope",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalSaveEnvelopeTest::RunTest(const FString&)
{
    for (int32 Race:{2,3,4})
    {
        auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
        auto* Source=NewObject<UPaxCampaignSubsystem>(Instance);auto* Loaded=NewObject<UPaxCampaignSubsystem>(Instance);
        const FString Directory=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/physical-envelope")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
        Source->SetSaveDirectoryForTesting(Directory);Loaded->SetSaveDirectoryForTesting(Directory);
        FPaxCampaignSetup Setup;Setup.PhysicalWorldVersion=1;Setup.bExpandedCatalog=true;Setup.SystemCount=32;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(Race);
        if (!TestTrue(TEXT("Real physical session starts for every race"),Source->NewCampaign(Setup))) {return false;}
        Source->SetAutoPauseMaskForTesting(0);Source->SetEmpireAIForTesting(1,false);Source->AdvanceForTesting(.37);Source->SetUserPaused(true);
        const uint64 Hash=Source->GetCampaign()->StateHash();
        if (!TestTrue(TEXT("Actual Envelope1 save accepts Format4"),Source->SaveSlot(1))
            ||!TestTrue(TEXT("Actual session loader validates and restores Format4"),Loaded->LoadSlot(1))) {return false;}
        TestTrue(TEXT("Masses, orbits, catalog and all domain fields survive the real save wrapper"),Loaded->GetCampaign()->StateHash()==Hash);
        TestTrue(TEXT("Physical clock remainder and pause survive save/load"),Loaded->IsPaused()&&FMath::IsNearlyEqual(Loaded->GetClockRemainder(),Source->GetClockRemainder(),1.e-10));
        const TArray<uint8> Packet=Source->BuildNetworkSnapshot();
        if (!TestTrue(TEXT("PXN2 produces bounded actual physical snapshot"),Packet.Num()>24&&Packet.Num()<2*1024*1024+4096)) {return false;}
        uint32 EnvelopeLength=0,CompressedLength=0;FMemory::Memcpy(&EnvelopeLength,Packet.GetData()+4,4);FMemory::Memcpy(&CompressedLength,Packet.GetData()+12,4);
        if (!TestTrue(TEXT("Actual compressed lengths respect unchanged transport caps"),EnvelopeLength>41&&EnvelopeLength<=2*1024*1024+1024&&CompressedLength==uint32(Packet.Num()-24))) {return false;}
        TArray<uint8> Envelope;Envelope.SetNumUninitialized(EnvelopeLength);
        if (!TestTrue(TEXT("The real PXN2 compressed physical envelope decompresses"),FCompression::UncompressMemory(NAME_Zlib,Envelope.GetData(),int64(EnvelopeLength),Packet.GetData()+24,int64(CompressedLength)))) {return false;}
        const FString SnapshotSlot=FPaths::ConvertRelativePathToFull(Directory/TEXT("slot-2.paxsave"));
        if (!TestTrue(TEXT("Only the test-owned snapshot slot is written"),FFileHelper::SaveArrayToFile(Envelope,*SnapshotSlot))
            ||!TestTrue(TEXT("The actual envelope validator accepts the network-produced payload"),Loaded->LoadSlot(2))) {return false;}
        TestTrue(TEXT("Snapshot envelope preserves all physical domain state"),Loaded->GetCampaign()->StateHash()==Hash);
        Envelope.Last()^=0x40;
        TestTrue(TEXT("Only the isolated corrupt envelope is changed"),FFileHelper::SaveArrayToFile(Envelope,*SnapshotSlot));
        TestFalse(TEXT("Physical envelope checksum corruption is rejected"),Loaded->LoadSlot(2));
        TestTrue(TEXT("Rejected physical envelope preserves the running campaign"),Loaded->GetCampaign()->StateHash()==Hash);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFreeFlightSaveUpgradeTest, "Pax.Campaign.Session.UpgradeSaveForDirectFlight",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFreeFlightSaveUpgradeTest::RunTest(const FString&)
{
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
    auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    const FString Directory=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/free-flight-envelope")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Session->SetSaveDirectoryForTesting(Directory);
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;
    Setup.PhysicalWorldVersion=Setup.CombatFeedbackVersion=Setup.ResearchPacingVersion=Setup.SalvageVersion=Setup.FleetRoutingVersion=1;
    if (!TestTrue(TEXT("Legacy rules start"), Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);
    Session->AdvanceForTesting(1.137);
    Session->SetUserPaused(true);
    if (!TestTrue(TEXT("Legacy rules save with an actual paused fraction"), Session->SaveSlot(1))) {return false;}
    const auto Tick=Session->GetCampaign()->GetState().Tick;
    const auto Fraction=Session->GetClockRemainder()/FPaxCampaign::TickSeconds;
    const auto AstronomicalDays=Session->GetCampaign()->GetAstronomicalDays(Fraction);
    const auto ClockText=Session->GetTimeText();
    const auto Slots=Session->GetSaveSlots();
    TestTrue(TEXT("The saved slot displays the same authoritative astronomical clock as the header"),
        !Slots.IsEmpty() && Slots[0].Detail.StartsWith(ClockText));
    if (!TestTrue(TEXT("The gameplay load upgrades old campaign rules"), Session->LoadSlot(1,true))) {return false;}
    const auto& Upgraded=Session->GetCampaign()->GetState();
    TestEqual(TEXT("Saved simulation clock remains intact"), Upgraded.Tick, Tick);
    TestEqual(TEXT("Fuel-free movement enabled"), Upgraded.Setup.FreeTravelVersion, 1);
    TestEqual(TEXT("Individual distance tactics enabled"), Upgraded.Setup.RangeTacticsVersion, 1);
    TestEqual(TEXT("Individual escort orders enabled on gameplay load"), Upgraded.Setup.EscortVersion, 1);
    TestTrue(TEXT("Old saves get the current orbital rate while preserving the exact displayed phase"),
        Upgraded.Setup.AstronomicalDaysPerSimSecondMillionths==FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths
        && FMath::IsNearlyEqual(Session->GetClockRemainder()/FPaxCampaign::TickSeconds,Fraction,1.e-10)
        && FMath::IsNearlyEqual(Session->GetCampaign()->GetAstronomicalDays(Fraction),AstronomicalDays,5.e-7));
    TestEqual(TEXT("Route mode removed"), Upgraded.Setup.FleetRoutingVersion, 0);
    const auto Hash=Session->GetCampaign()->StateHash();
    TestTrue(TEXT("The game saves and reloads the current format"), Session->SaveSlot(2) && Session->LoadSlot(2,true));
    TestEqual(TEXT("Repeated gameplay load preserves the upgraded state"), Session->GetCampaign()->StateHash(), Hash);
    return true;
}
