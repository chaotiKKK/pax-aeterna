#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignNetCommand.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxUiTheme.h"
#include "PaxGameUserSettings.h"
#include "PaxStartupGuard.h"
#include "PaxUiTestSettings.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "FPaxResearchCatalog.h"
#include "UObject/StrongObjectPtr.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
	UPaxCampaignSubsystem* TestCampaign()
	{
		UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
		return NewObject<UPaxCampaignSubsystem>(Instance);
	}
	void DisableEventPauses(UPaxCampaignSubsystem* Session)
	{
		for (int32 Kind = 0; Kind <= static_cast<int32>(EPaxCampaignEventKind::JumpDetected); ++Kind)
		{
			Session->SetAutoPause(Kind, false);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignGroupWireTest, "Pax.Campaign.Network.GroupCommandWire",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignGroupWireTest::RunTest(const FString& Parameters)
{
	FPaxCampaignCommand Order;
	Order.Kind = EPaxCampaignCommandKind::Navigate; Order.EmpireId = 99;
	Order.ShipIds = {1, 2, 3}; Order.PlanetId = 11; Order.X = 420; Order.Y = -370;
	FPaxCampaignNetCommand Wire = FPaxCampaignNetCommand::FromDomain(Order);
	TestTrue(TEXT("A planet navigation group is admitted by the bounded wire format"), Wire.IsWellFormed());
	const FPaxCampaignCommand Received = Wire.ToDomain(1);
	TestTrue(TEXT("Every selected ship crosses the actual command adapter"), Received.ShipIds == Order.ShipIds);
	TestEqual(TEXT("The connection identity replaces the claimed empire"), Received.EmpireId, 1);
	TestEqual(TEXT("The planet target survives transport"), Received.PlanetId, 11);
	Wire.Kind = static_cast<int32>(EPaxCampaignCommandKind::Attack);
	Wire.TargetShipId = 4;
	TestTrue(TEXT("Context attack crosses the same command adapter"), Wire.IsWellFormed());
	Wire.ShipIds.Init(1, FPaxCampaign::MaxCommandShips + 1);
	TestFalse(TEXT("An oversized selected fleet is rejected before RPC submission"), Wire.IsWellFormed());
	Wire.ShipIds = {1, 1};
	TestFalse(TEXT("Duplicate identities cannot multiply a command"), Wire.IsWellFormed());
	Wire.ShipIds = {1, -2};
	TestFalse(TEXT("Invalid selected identities are rejected"), Wire.IsWellFormed());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignClockTest, "Pax.Campaign.Session.ClockAndPause",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignClockTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* A = TestCampaign();
	UPaxCampaignSubsystem* B = TestCampaign();
	FPaxCampaignSetup Setup;
	Setup.Seed = 873;
	if (!TestTrue(TEXT("First campaign starts"), A->NewCampaign(Setup))
		|| !TestTrue(TEXT("Independent comparison starts"), B->NewCampaign(Setup))) { return false; }
	DisableEventPauses(A); DisableEventPauses(B);
	A->AdvanceForTesting(1.7);
	B->AdvanceForTesting(0.2); B->AdvanceForTesting(0.5); B->AdvanceForTesting(1.0);
	TestEqual(TEXT("Different frame splits produce the same complete state"), A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());
	TestEqual(TEXT("Only complete fixed steps run"), A->GetCampaign()->GetState().Tick, uint64(17));
	const double Remainder = A->GetClockRemainder();
	A->SetUserPaused(true); A->SetMenuPaused(true); A->SetMenuPaused(false);
	TestTrue(TEXT("Closing a menu preserves manual pause"), A->IsPaused());
	A->AdvanceForTesting(20.0);
	TestEqual(TEXT("Paused simulation does not advance"), A->GetCampaign()->GetState().Tick, uint64(17));
	TestTrue(TEXT("Paused wall time is not accumulated"), FMath::IsNearlyEqual(A->GetClockRemainder(), Remainder, 1.e-8));
	A->SetUserPaused(false); A->AdvanceForTesting(0.3);
	TestEqual(TEXT("Resume adds only new time and the pre-pause fraction"), A->GetCampaign()->GetState().Tick, uint64(20));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalClockSpeedTest,"Pax.Campaign.Session.PhysicalSpeedAndPause",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalClockSpeedTest::RunTest(const FString&)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = 1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    TArray<UPaxCampaignSubsystem*> Sessions;
    constexpr double WallSeconds = .89;
    for (int32 Speed : {1,2,4})
    {
        auto* Session = TestCampaign();
        if (!TestTrue(TEXT("New physical session starts"),Session->NewCampaign(Setup))) { return false; }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetEmpireAIForTesting(1,false);
        FPaxCampaignCommand Research; Research.Kind=EPaxCampaignCommandKind::Research; Research.DefinitionId=1115;
        FPaxCampaignCommand Navigate; Navigate.Kind=EPaxCampaignCommandKind::Navigate; Navigate.ShipId=1;
        if (!TestTrue(TEXT("Research and a real steering command are activated"),
            Session->SubmitCommand(Research) && Session->SubmitCommand(Navigate))) { return false; }
        Session->SetSpeed(Speed);
        Session->AdvanceForTesting(WallSeconds);
        const auto* Game=Session->GetCampaign();
        const double Fraction=Session->GetClockRemainder()/FPaxCampaign::TickSeconds;
        TestTrue(TEXT("Orbit phase advances by the chosen game speed"),
            FMath::IsNearlyEqual(Game->GetAstronomicalDays(Fraction),WallSeconds*Speed*.1,1.e-8));
        Sessions.Add(Session);
    }
    const auto* Slow=Sessions[0]->GetCampaign(); const auto* Fast=Sessions[2]->GetCampaign();
    const auto A=Slow->GetShipLocalPosition(1),B=Fast->GetShipLocalPosition(1);
    TestTrue(TEXT("4x also advances real ship navigation and research faster than 1x"),
        FMath::Sqrt(B.X*B.X+B.Y*B.Y)<FMath::Sqrt(A.X*A.X+A.Y*A.Y)
        && Fast->GetResearchWork(0,1115)>Slow->GetResearchWork(0,1115));

    auto* Paused=Sessions[2];
    Paused->SetUserPaused(true);
    const auto Hash=Fast->StateHash();
    const auto Remainder=Paused->GetClockRemainder();
    const auto BeforeText=Paused->GetTimeText();
    Paused->SetSpeed(1);
    Paused->AdvanceForTesting(10.0);
    TestTrue(TEXT("Pausing and changing speed freeze both domain and displayed astronomical clock"),
        Paused->IsPaused() && Hash==Fast->StateHash() && Remainder==Paused->GetClockRemainder() && BeforeText==Paused->GetTimeText());

    Sessions[0]->AdvanceForTesting(WallSeconds*3);
    Sessions[1]->AdvanceForTesting(WallSeconds);
    TestTrue(TEXT("Equivalent time at 1x, 2x and 4x gives the same authoritative state"),
        Sessions[0]->GetCampaign()->StateHash()==Hash && Sessions[1]->GetCampaign()->StateHash()==Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHalfSpeedTest, "Pax.Campaign.Session.HalfSpeed",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxHalfSpeedTest::RunTest(const FString&)
{
    auto* Half = TestCampaign();
    auto* Normal = TestCampaign();
    FPaxCampaignSetup Setup;
    Setup.Seed = 20261223;
    if (!TestTrue(TEXT("Half-speed campaign starts"), Half->NewCampaign(Setup))
        || !TestTrue(TEXT("Normal-speed control starts"), Normal->NewCampaign(Setup))) { return false; }
    DisableEventPauses(Half); DisableEventPauses(Normal);
    if (!TestTrue(TEXT("Both AI factions stay passive for the timing comparison"),
        Half->SetEmpireAIForTesting(1, false).Ok() && Normal->SetEmpireAIForTesting(1, false).Ok())) { return false; }
    TestEqual(TEXT("A new campaign starts at 1x"), Half->GetSpeed(), 1);
    TestEqual(TEXT("The header button reaches half speed in one click from 1x"), UPaxCampaignSubsystem::NextSpeed(1), 0);
    TestEqual(TEXT("The header button continues 0.5x -> 4x"), UPaxCampaignSubsystem::NextSpeed(0), 4);
    TestEqual(TEXT("The header button continues 4x -> 2x"), UPaxCampaignSubsystem::NextSpeed(4), 2);
    TestEqual(TEXT("The header button continues 2x -> 1x"), UPaxCampaignSubsystem::NextSpeed(2), 1);
    Half->SetSpeed(0);
    TestEqual(TEXT("Half speed is stored as tempo code 0"), Half->GetSpeed(), 0);
    TestTrue(TEXT("Half speed maps to a 0.5x simulation multiplier"), FMath::IsNearlyEqual(Half->GetSpeedFactor(), 0.5, 1.e-12));
    TestEqual(TEXT("Half speed has a readable label"), UPaxCampaignSubsystem::SpeedLabel(0), FPaxLocalization::Translate(TEXT("0,5×")));
    for (int32 Unsupported : {3, 8, -1})
    {
        Normal->SetSpeed(Unsupported);
        TestEqual(TEXT("An unsupported tempo value keeps the current speed"), Normal->GetSpeed(), 1);
    }

    // 0.5x over 1.0 s real time must equal 1x over 0.5 s real time.
    const uint64 ExpectedTicks = static_cast<uint64>(FMath::RoundToInt(0.5 / FPaxCampaign::TickSeconds));
    Half->AdvanceForTesting(1.0);
    Normal->SetSpeed(1);
    Normal->AdvanceForTesting(0.5);
    TestEqual(TEXT("Half speed advances the expected fixed ticks in 1.0 s of real time"), Half->GetCampaign()->GetState().Tick, ExpectedTicks);
    TestEqual(TEXT("The 1x control advances the same ticks in 0.5 s"), Normal->GetCampaign()->GetState().Tick, ExpectedTicks);
    TestEqual(TEXT("Half speed and the shorter 1x run reach the same domain state"), Half->GetCampaign()->StateHash(), Normal->GetCampaign()->StateHash());

    // Save and load the half-speed state through the real envelope.
    auto* Loader = TestCampaign();
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Half->SetSaveDirectoryForTesting(Directory); Loader->SetSaveDirectoryForTesting(Directory);
    Half->AdvanceForTesting(0.1);
    const uint64 SavedHash = Half->GetCampaign()->StateHash();
    const double SavedRemainder = Half->GetClockRemainder();
    if (!TestTrue(TEXT("Half speed saves to the real envelope"), Half->SaveSlot(1))
        || !TestTrue(TEXT("Half speed loads in an independent subsystem"), Loader->LoadSlot(1))) { return false; }
    TestEqual(TEXT("Half speed survives the save roundtrip"), Loader->GetSpeed(), 0);
    TestTrue(TEXT("Loaded half speed keeps 0.5x, remainder and state"),
        FMath::IsNearlyEqual(Loader->GetSpeedFactor(), 0.5, 1.e-12)
        && FMath::IsNearlyEqual(Loader->GetClockRemainder(), SavedRemainder, 1.e-9)
        && Loader->GetCampaign()->StateHash() == SavedHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignSaveTest, "Pax.Campaign.Session.SaveRoundtrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignSaveTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* A = TestCampaign();
	UPaxCampaignSubsystem* B = TestCampaign();
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	A->SetSaveDirectoryForTesting(Directory); B->SetSaveDirectoryForTesting(Directory);
	TestFalse(TEXT("An inactive game cannot be saved"), A->SaveSlot(1));
	FPaxCampaignSetup Setup; Setup.Seed = 1987;
	if (!TestTrue(TEXT("Campaign starts"), A->NewCampaign(Setup))) { return false; }
	DisableEventPauses(A); A->SetSpeed(4); A->AdvanceForTesting(0.113);
	A->SetAutoPauseMaskForTesting(1u << static_cast<uint32>(EPaxCampaignEventKind::JumpDetected));
	const uint64 OriginalHash = A->GetCampaign()->StateHash();
	const double OriginalRemainder = A->GetClockRemainder();
	if (!TestTrue(TEXT("Actual file save succeeds"), A->SaveSlot(1))) { return false; }
	const TArray<FPaxCampaignSaveSlotInfo> Slots = A->GetSaveSlots();
	TestTrue(TEXT("Slot metadata identifies a valid saved campaign"), Slots.Num() == 5 && Slots[0].bExists && Slots[0].bValid);
	A->AdvanceForTesting(2.0);
	if (!TestTrue(TEXT("Saved state can be loaded"), A->LoadSlot(1))
		|| !TestTrue(TEXT("The same slot can start an independent session"), B->LoadSlot(1))) { return false; }
	TestEqual(TEXT("Every domain field survives the roundtrip"), A->GetCampaign()->StateHash(), OriginalHash);
	TestTrue(TEXT("New research event autopause survives the actual envelope and independent load"),A->GetAutoPause(static_cast<int32>(EPaxCampaignEventKind::JumpDetected)) && B->GetAutoPause(static_cast<int32>(EPaxCampaignEventKind::JumpDetected)));
	TestEqual(TEXT("Speed survives the roundtrip"), A->GetSpeed(), 4);
	TestTrue(TEXT("Sub-tick time survives the roundtrip"), FMath::IsNearlyEqual(A->GetClockRemainder(), OriginalRemainder, 1.e-8));
	A->AdvanceForTesting(0.37); B->AdvanceForTesting(0.37);
	TestEqual(TEXT("Loaded games continue identically"), A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());
	const uint64 BeforeBadLoad = A->GetCampaign()->StateHash();
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.paxsave")), true, false);
	if (!TestEqual(TEXT("The isolated test creates one real slot file"), Files.Num(), 1)) { return false; }
	const TArray<uint8> Corrupt{0, 1, 2, 3, 4};
	TestTrue(TEXT("Only the test-owned slot is corrupted"), FFileHelper::SaveArrayToFile(Corrupt, *(Directory / Files[0])));
	TestFalse(TEXT("A corrupt save is rejected"), A->LoadSlot(1));
	TestEqual(TEXT("A rejected load preserves the running game"), A->GetCampaign()->StateHash(), BeforeBadLoad);
	TestFalse(TEXT("The rejected load gives a readable error"), A->GetLastError().IsEmpty());
	TestFalse(TEXT("Out-of-range slots cannot escape the save directory"), A->SaveSlot(0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignSaveReplaceTest, "Pax.Campaign.Session.SaveReplacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignSaveReplaceTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Session->SetSaveDirectoryForTesting(Directory);
	FPaxCampaignSetup Setup;
	if (!Session->NewCampaign(Setup) || !Session->SaveSlot(1)) { AddError(TEXT("Initial isolated save failed")); return false; }
	const FString Path = FPaths::ConvertRelativePathToFull(Directory / TEXT("slot-1.paxsave"));
	TArray<uint8> First, Second, Backup, AfterFailure;
	if (!FFileHelper::LoadFileToArray(First, *Path)) { AddError(TEXT("Initial save cannot be read")); return false; }
	DisableEventPauses(Session); Session->AdvanceForTesting(1.0);
	if (!TestTrue(TEXT("An existing slot can be replaced"), Session->SaveSlot(1))) { return false; }
	TestTrue(TEXT("Replacement retains the preceding bytes in the backup"), FFileHelper::LoadFileToArray(Backup, *(Path + TEXT(".bak"))) && Backup == First);
	TestTrue(TEXT("Replacement publishes the new complete save"), FFileHelper::LoadFileToArray(Second, *Path) && Second != First);
#if PLATFORM_WINDOWS
	// Permit the backup read, but deny deletion/replacement of this test-owned file.
	HANDLE Locked = ::CreateFileW(*Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (!TestTrue(TEXT("Test acquires a replacement-denying file handle"), Locked != INVALID_HANDLE_VALUE)) { return false; }
	Session->AdvanceForTesting(1.0);
	const bool bSavedWhileLocked = Session->SaveSlot(1);
	::CloseHandle(Locked);
	TestFalse(TEXT("A denied replacement reports failure"), bSavedWhileLocked);
	TestTrue(TEXT("A denied replacement preserves the original slot byte for byte"), FFileHelper::LoadFileToArray(AfterFailure, *Path) && AfterFailure == Second);
	TestTrue(TEXT("The preserved slot remains loadable"), Session->LoadSlot(1));
	TestTrue(TEXT("Saving works again after the lock is released"), Session->SaveSlot(1));
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignSaveSlotTimestampTest, "Pax.Campaign.Session.SaveSlotTimestamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignSaveSlotTimestampTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Session->SetSaveDirectoryForTesting(Directory);
	FPaxCampaignSetup Setup;
	Setup.Seed = 711869;
	Setup.bExpandedCatalog = true;
	Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = 1;
	Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
	if (!TestTrue(TEXT("The historical campaign profile starts"), Session->NewCampaign(Setup))
		|| !TestTrue(TEXT("The historical campaign writes a real slot"), Session->SaveSlot(2))) { return false; }
	const FString Path = Directory / TEXT("slot-2.paxsave");
	const FDateTime WriteTimeUtc(2024, 11, 24, 14, 35);
	if (!TestTrue(TEXT("A fixed UTC write time is attached to the test file"),
		IFileManager::Get().SetTimeStamp(*Path, WriteTimeUtc))) { return false; }

	const auto Slots = Session->GetSaveSlots();
	if (!TestEqual(TEXT("The slot listing reports the full set of slots"), Slots.Num(), 5)
		|| !TestTrue(TEXT("The historical slot is still valid"), Slots[1].bExists && Slots[1].bValid)) { return false; }
	TestEqual(TEXT("GetSaveSlots reports the actual UTC modification time"), Slots[1].Timestamp, WriteTimeUtc);
	TestEqual(TEXT("The detail contains one readable date alongside the campaign metadata"), Slots[1].Detail,
		FString(TEXT("Tag 1 · 00:00 · 8 Systeme · Seed 711869 · Datei geändert 24.11.2024 14:35 UTC")));
	TestEqual(TEXT("An empty slot has no placeholder date"), Slots[0].Detail, FString(TEXT("Leer")));
	TestTrue(TEXT("The listed historical slot is still loadable"), Session->LoadSlot(2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignAutosaveTest, "Pax.Campaign.Session.Autosave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignAutosaveTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Session->SetSaveDirectoryForTesting(Directory);
	FPaxCampaignSetup Setup;
	if (!TestTrue(TEXT("Campaign starts for autosave"), Session->NewCampaign(Setup))) { return false; }
	DisableEventPauses(Session);
	TestEqual(TEXT("Only the five manual slots are listed before the first autosave"), Session->GetSaveSlots().Num(), 5);
	Session->AdvanceAutosaveForTesting(179.0);
	TestEqual(TEXT("Before three minutes no automatic save exists"), Session->GetSaveSlots().Num(), 5);
	Session->AdvanceForTesting(2.0);
	Session->AdvanceAutosaveForTesting(1.0);
	const auto Slots = Session->GetSaveSlots();
	if (!TestEqual(TEXT("The automatic slot appears after three running minutes"), Slots.Num(), 6)) { return false; }
	TestTrue(TEXT("The automatic slot exists, is valid and is named as autosave"),
		Slots.Last().Slot == UPaxCampaignSubsystem::AutosaveSlot && Slots.Last().bExists && Slots.Last().bValid
		&& Slots.Last().Title.StartsWith(TEXT("Automatisch gespeichert")));
	const uint64 Hash = Session->GetCampaign()->StateHash();
	if (!TestTrue(TEXT("The automatic save can be loaded"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot))) { return false; }
	TestEqual(TEXT("Loading the autosave restores the saved state"), Session->GetCampaign()->StateHash(), Hash);
	Session->SetUserPaused(true);
	Session->AdvanceAutosaveForTesting(400.0);
	TestEqual(TEXT("A paused campaign does not autosave"), Session->GetSaveSlots().Num(), 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignAutosaveRotationTest, "Pax.Campaign.Session.AutosaveRotation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignAutosaveRotationTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Session->SetSaveDirectoryForTesting(Directory);
	FPaxCampaignSetup Setup;
	if (!TestTrue(TEXT("Campaign starts for rotating autosaves"), Session->NewCampaign(Setup))) { return false; }
	DisableEventPauses(Session);
	uint64 Hashes[4];
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Session->AdvanceForTesting(1.0);
		Hashes[Index] = Session->GetCampaign()->StateHash();
		if (!TestTrue(TEXT("Automatic copy can be written"), Session->SaveAutosave())) { AddError(Session->GetLastError()); return false; }
	}
	const auto Slots = Session->GetSaveSlots();
	if (!TestEqual(TEXT("Five manual slots and three automatic copies are listed"), Slots.Num(), 8)) { return false; }
	for (int32 Offset = 0; Offset < UPaxCampaignSubsystem::AutosaveSlotCount; ++Offset)
	{
		const auto& Info = Slots[5 + Offset];
		TestEqual(TEXT("Automatic slots are ordered newest first"), Info.Slot, UPaxCampaignSubsystem::AutosaveSlot + Offset);
		TestTrue(TEXT("Rotating automatic copy exists and is valid"), Info.bExists && Info.bValid);
		TestTrue(TEXT("Automatic copy is named as autosave"), Info.Title.StartsWith(TEXT("Automatisch gespeichert")));
	}
	if (!TestTrue(TEXT("Oldest automatic copy loads"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot + 2))) { return false; }
	TestEqual(TEXT("Oldest copy holds the third newest state"), Session->GetCampaign()->StateHash(), Hashes[1]);
	if (!TestTrue(TEXT("Previous automatic copy loads"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot + 1))) { return false; }
	TestEqual(TEXT("Previous copy holds the second newest state"), Session->GetCampaign()->StateHash(), Hashes[2]);
	if (!TestTrue(TEXT("Newest automatic copy loads"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot))) { return false; }
	TestEqual(TEXT("Newest copy holds the latest state"), Session->GetCampaign()->StateHash(), Hashes[3]);
	if (!TestTrue(TEXT("Exit save writes a new automatic copy"), Session->SaveBeforeExit())) { AddError(Session->GetLastError()); return false; }
	if (!TestTrue(TEXT("The previous newest copy remains loadable"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot + 1))) { return false; }
	TestEqual(TEXT("Exit save rotated the previous newest copy"), Session->GetCampaign()->StateHash(), Hashes[3]);
	if (!TestTrue(TEXT("The older copy remains loadable"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot + 2))) { return false; }
	TestEqual(TEXT("Exit save kept the older copy"), Session->GetCampaign()->StateHash(), Hashes[2]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignSaveFallbackTest, "Pax.Campaign.Session.SaveFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignSaveFallbackTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Session->SetSaveDirectoryForTesting(Directory);
	FPaxCampaignSetup Setup;
	if (!TestTrue(TEXT("Campaign starts for save fallback"), Session->NewCampaign(Setup))) { return false; }
	DisableEventPauses(Session);
	const TArray<uint8> Corrupt{0, 1, 2, 3, 4};
	Session->AdvanceForTesting(1.0);
	const uint64 FirstHash = Session->GetCampaign()->StateHash();
	if (!TestTrue(TEXT("First manual save succeeds"), Session->SaveSlot(1))) { return false; }
	Session->AdvanceForTesting(1.0);
	const uint64 SecondHash = Session->GetCampaign()->StateHash();
	if (!TestTrue(TEXT("Replacement manual save succeeds"), Session->SaveSlot(1))) { return false; }
	const FString PrimaryPath = Directory / TEXT("slot-1.paxsave");
	if (!TestTrue(TEXT("Test damages the primary manual slot"), FFileHelper::SaveArrayToFile(Corrupt, *PrimaryPath))) { return false; }
	const auto DamagedSlots = Session->GetSaveSlots();
	if (!TestEqual(TEXT("Manual slot listing keeps five entries without automatic copies"), DamagedSlots.Num(), 5)) { return false; }
	TestTrue(TEXT("A damaged manual slot is listed as readable through its backup"), DamagedSlots[0].bExists && DamagedSlots[0].bValid);
	TestTrue(TEXT("The listing reports the backup"), DamagedSlots[0].Detail.Contains(TEXT("Sicherung wird verwendet")));
	if (!TestTrue(TEXT("Load automatically falls back to the backup"), Session->LoadSlot(1))) { return false; }
	TestEqual(TEXT("The backup restores the previous complete state"), Session->GetCampaign()->StateHash(), FirstHash);
	if (!TestTrue(TEXT("Test damages the backup as well"), FFileHelper::SaveArrayToFile(Corrupt, *(PrimaryPath + TEXT(".bak"))))) { return false; }
	const uint64 KeptHash = Session->GetCampaign()->StateHash();
	TestFalse(TEXT("Load fails when primary and backup are damaged"), Session->LoadSlot(1));
	TestEqual(TEXT("A failed fallback load preserves the running game"), Session->GetCampaign()->StateHash(), KeptHash);
	TestFalse(TEXT("A failed fallback load gives a readable error"), Session->GetLastError().IsEmpty());
	uint64 AutoHashes[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Session->AdvanceForTesting(1.0);
		AutoHashes[Index] = Session->GetCampaign()->StateHash();
		if (!TestTrue(TEXT("Automatic copy succeeds"), Session->SaveAutosave())) { return false; }
	}
	const FString AutoNewest = Directory / TEXT("slot-6.paxsave");
	const FString AutoPrevious = Directory / TEXT("slot-7.paxsave");
	const FString AutoOldest = Directory / TEXT("slot-8.paxsave");
	TestTrue(TEXT("Test damages the newest automatic copy"), FFileHelper::SaveArrayToFile(Corrupt, *AutoNewest));
	const auto AutoSlots = Session->GetSaveSlots();
	const FPaxCampaignSaveSlotInfo* AutoInfo = AutoSlots.FindByPredicate([](const FPaxCampaignSaveSlotInfo& Info)
		{ return Info.Slot == UPaxCampaignSubsystem::AutosaveSlot; });
	if (!TestNotNull(TEXT("The newest automatic slot is listed"), AutoInfo)) { return false; }
	TestTrue(TEXT("The newest automatic slot is readable through its fallback"), AutoInfo->bExists && AutoInfo->bValid);
	TestTrue(TEXT("The newest automatic slot reports the fallback"), AutoInfo->Detail.Contains(TEXT("Sicherung wird verwendet")));
	if (!TestTrue(TEXT("The newest automatic slot loads its fallback"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot))) { return false; }
	TestEqual(TEXT("The newest automatic slot falls back to the previous copy"), Session->GetCampaign()->StateHash(), AutoHashes[1]);
	TestTrue(TEXT("Test damages the previous automatic copy"), FFileHelper::SaveArrayToFile(Corrupt, *AutoPrevious));
	if (!TestTrue(TEXT("The newest automatic slot falls back to the oldest copy"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot))) { return false; }
	TestEqual(TEXT("The oldest automatic copy restores its state"), Session->GetCampaign()->StateHash(), AutoHashes[0]);
	TestTrue(TEXT("Test damages the oldest automatic copy"), FFileHelper::SaveArrayToFile(Corrupt, *AutoOldest));
	const uint64 AutoKeptHash = Session->GetCampaign()->StateHash();
	TestFalse(TEXT("All damaged automatic copies are rejected"), Session->LoadSlot(UPaxCampaignSubsystem::AutosaveSlot));
	TestEqual(TEXT("A rejected automatic fallback preserves the running game"), Session->GetCampaign()->StateHash(), AutoKeptHash);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignExportImportTest, "Pax.Campaign.Session.ExportImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignExportImportTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Source = TestCampaign();
	const FString SourceDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Source->SetSaveDirectoryForTesting(SourceDirectory);
	FPaxCampaignSetup Setup; Setup.Seed = 4242;
	if (!TestTrue(TEXT("Campaign starts for export"), Source->NewCampaign(Setup))) { return false; }
	DisableEventPauses(Source);
	Source->AdvanceForTesting(1.25);
	const uint64 ExportedHash = Source->GetCampaign()->StateHash();
	if (!TestTrue(TEXT("Source slot saves"), Source->SaveSlot(1))) { return false; }
	const FString ExportDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits) / TEXT("exports"));
	const FString ExportPath = ExportDirectory / TEXT("transfer.paxsave");
	if (!TestTrue(TEXT("A save slot can be exported"), Source->ExportSlot(1, ExportPath))) { AddError(Source->GetLastError()); return false; }
	TestTrue(TEXT("The export creates a non-empty file"), IFileManager::Get().FileSize(*ExportPath) > 0);
	const FString DefaultPath = Source->GetDefaultExportPath(2);
	TestTrue(TEXT("The default export path is in the export folder"), DefaultPath.EndsWith(TEXT("PaxAeterna-Slot-2.paxsave")) && DefaultPath.Contains(TEXT("Exports")));
	TestFalse(TEXT("Export refuses to overwrite its own slot file"), Source->ExportSlot(1, SourceDirectory / TEXT("slot-1.paxsave")));
	TestFalse(TEXT("Export refuses an empty path"), Source->ExportSlot(1, FString()));
	TestFalse(TEXT("Export refuses an empty slot"), Source->ExportSlot(5, ExportPath));
	Source->AdvanceForTesting(1.0);
	if (!TestTrue(TEXT("Second source save succeeds"), Source->SaveSlot(1))) { return false; }
	const TArray<uint8> Corrupt{9, 8, 7, 6, 5};
	if (!TestTrue(TEXT("Test damages the source primary file"),
		FFileHelper::SaveArrayToFile(Corrupt, *(SourceDirectory / TEXT("slot-1.paxsave"))))) { return false; }
	const FString BackupExportPath = ExportDirectory / TEXT("backup.paxsave");
	if (!TestTrue(TEXT("Export automatically falls back to the backup"), Source->ExportSlot(1, BackupExportPath)))
	{ AddError(Source->GetLastError()); return false; }
	UPaxCampaignSubsystem* Target = TestCampaign();
	const FString TargetDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/CampaignTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Target->SetSaveDirectoryForTesting(TargetDirectory);
	if (!TestTrue(TEXT("An exported file imports into another slot"), Target->ImportSlot(ExportPath, 3)))
	{ AddError(Target->GetLastError()); return false; }
	if (!TestTrue(TEXT("The imported slot loads"), Target->LoadSlot(3))) { return false; }
	TestEqual(TEXT("The imported state matches the exported campaign"), Target->GetCampaign()->StateHash(), ExportedHash);
	const auto TargetSlots = Target->GetSaveSlots();
	TestTrue(TEXT("The imported slot is listed as valid"), TargetSlots.Num() >= 3 && TargetSlots[2].Slot == 3 && TargetSlots[2].bExists && TargetSlots[2].bValid);
	if (!TestTrue(TEXT("The backup export imports as well"), Target->ImportSlot(BackupExportPath, 4))) { return false; }
	if (!TestTrue(TEXT("The backup-exported slot loads"), Target->LoadSlot(4))) { return false; }
	TestEqual(TEXT("The backup-exported state matches the original state"), Target->GetCampaign()->StateHash(), ExportedHash);
	const FString CorruptPath = ExportDirectory / TEXT("broken.paxsave");
	if (!TestTrue(TEXT("Test writes a damaged import file"), FFileHelper::SaveArrayToFile(Corrupt, *CorruptPath))) { return false; }
	const uint64 BeforeRejectedImport = Target->GetCampaign()->StateHash();
	TestFalse(TEXT("A damaged import file is rejected"), Target->ImportSlot(CorruptPath, 4));
	TestFalse(TEXT("A rejected import gives a readable error"), Target->GetLastError().IsEmpty());
	if (!TestTrue(TEXT("The existing target slot remains loadable"), Target->LoadSlot(4))) { return false; }
	TestEqual(TEXT("A rejected import preserves the target slot"), Target->GetCampaign()->StateHash(), BeforeRejectedImport);
	TestFalse(TEXT("Import refuses automatic slots"), Target->ImportSlot(ExportPath, UPaxCampaignSubsystem::AutosaveSlot));
	TestFalse(TEXT("Import refuses invalid slots"), Target->ImportSlot(ExportPath, 0));
	TestFalse(TEXT("Import refuses a missing file"), Target->ImportSlot(ExportDirectory / TEXT("missing.paxsave"), 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignAiProfileTest, "Pax.Campaign.Session.AiProfiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignAiProfileTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Aggressive AI scouts earlier than balanced and defensive"),
		FPaxCampaign::AiScoutStartTickFor(2) < FPaxCampaign::AiScoutStartTickFor(1)
		&& FPaxCampaign::AiScoutStartTickFor(1) < FPaxCampaign::AiScoutStartTickFor(0));
	TestTrue(TEXT("Aggressive AI builds more warships and accepts equal strength"),
		FPaxCampaign::AiDesiredWarshipsFor(2, 2) > FPaxCampaign::AiDesiredWarshipsFor(1, 2)
		&& FPaxCampaign::AiDesiredWarshipsFor(1, 2) > FPaxCampaign::AiDesiredWarshipsFor(0, 2)
		&& FPaxCampaign::AiTreatsEqualStrengthAsReady(2) && !FPaxCampaign::AiTreatsEqualStrengthAsReady(1)
		&& FPaxCampaign::AiAttackMarginFor(0) == 1 && FPaxCampaign::AiAttackMarginFor(2) == 0);
	UPaxCampaignSubsystem* Session = TestCampaign();
	FPaxCampaignSetup BadGoal;
	BadGoal.bExpandedCatalog = true; BadGoal.CampaignGoal = 4;
	TestFalse(TEXT("An unknown campaign goal is rejected"), Session->NewCampaign(BadGoal));
	FPaxCampaignSetup BadDifficulty;
	BadDifficulty.bExpandedCatalog = true; BadDifficulty.AiDifficulty = 3;
	TestFalse(TEXT("An unknown difficulty is rejected"), Session->NewCampaign(BadDifficulty));
	FPaxCampaignSetup Setup;
	if (!TestTrue(TEXT("Campaign starts for the AI profile"), Session->NewCampaign(Setup))) { return false; }
	TestEqual(TEXT("Legacy campaign keeps neutral difficulty"), Session->GetCampaign()->GetAiDifficultyFor(1), 1);
	FPaxCampaignSetup Admiral;
	Admiral.bExpandedCatalog = true; Admiral.CampaignGoal = 2; Admiral.AiDifficulty = 2;
	if (!TestTrue(TEXT("Campaign with admiral and research goal starts"), Session->NewCampaign(Admiral))) { return false; }
	TestEqual(TEXT("The live domain stores the difficulty"), Session->GetCampaign()->GetState().Setup.AiDifficulty, 2);
	TestEqual(TEXT("Rival AI reads the stored difficulty"), Session->GetCampaign()->GetAiDifficultyFor(1), 2);
	TestEqual(TEXT("An AI-run player empire uses the neutral level"), Session->GetCampaign()->GetAiDifficultyFor(0), 1);
	TestEqual(TEXT("The live domain stores the campaign goal"), Session->GetCampaign()->GetState().Setup.CampaignGoal, 2);
	TestEqual(TEXT("Goal progress follows the stored goal"), static_cast<int32>(Session->GetCampaign()->GetGoalProgress(0).Goal), static_cast<int32>(EPaxCampaignGoal::Research));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignUiRulesTest, "Pax.Campaign.Session.UiRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignUiRulesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Android halves the effect budget"), APaxCampaignVisualsActor::ResolveEffectCapacity(true), 100);
	TestEqual(TEXT("Desktop keeps the full effect budget"), APaxCampaignVisualsActor::ResolveEffectCapacity(false), 200);
	TestEqual(TEXT("Android touch targets are 48 dp"), FPaxUiTheme::AndroidTouchTarget, 48.f);
	TestEqual(TEXT("Core research label translates"), FPaxLocalization::Translate(FString(TEXT("Forschung")), 1), FString(TEXT("Research")));
	TestEqual(TEXT("Research goal action translates"), FPaxLocalization::Translate(FString(TEXT("Als Forschungsziel setzen")), 1), FString(TEXT("Set as research goal")));
	TestEqual(TEXT("Startup guard title translates"), FPaxLocalization::Translate(FString(TEXT("Startwächter · Sicherer Grafikmodus")), 1), FString(TEXT("Startup guard · Safe graphics mode")));
	TestEqual(TEXT("Startup guard safe action translates"), FPaxLocalization::Translate(FString(TEXT("Sicheren Grafikmodus starten")), 1), FString(TEXT("Start in safe graphics mode")));
	TestEqual(TEXT("Startup guard normal action translates"), FPaxLocalization::Translate(FString(TEXT("Normal starten")), 1), FString(TEXT("Start normally")));
	TestEqual(TEXT("Stored German title translates"), FPaxLocalization::Translate(FString(TEXT("Automatisch gespeichert")), 1), FString(TEXT("Autosave")));
	TestEqual(TEXT("German stays unchanged"), FPaxLocalization::Translate(FString(TEXT("Forschung")), 0), FString(TEXT("Forschung")));
	UPaxGameUserSettings* Settings = NewObject<UPaxGameUserSettings>(GetTransientPackage());
	Settings->SetToDefaults();
	TestEqual(TEXT("Default language is German"), Settings->GetLanguage(), 0);
	TestEqual(TEXT("Default AI is balanced"), Settings->GetAiAggression(), 1);
	TestEqual(TEXT("Default text scale is 100 percent"), Settings->GetTextScale(), 1.f);
	TestEqual(TEXT("Default frame rate limit is 60"), FMath::RoundToInt(Settings->GetFrameRateLimit()), 60);
	Settings->SetFrameRateLimit(75.f); Settings->ValidateSettings();
	TestEqual(TEXT("Unsupported frame limits fall back to 60"), FMath::RoundToInt(Settings->GetFrameRateLimit()), 60);
	TestEqual(TEXT("Frame rate cycles 60 to 120"), FMath::RoundToInt(UPaxGameUserSettings::NextFrameRateLimit(60.f)), 120);
	TestEqual(TEXT("Frame rate cycles 120 to 144"), FMath::RoundToInt(UPaxGameUserSettings::NextFrameRateLimit(120.f)), 144);
	TestEqual(TEXT("Frame rate cycles 144 to 30"), FMath::RoundToInt(UPaxGameUserSettings::NextFrameRateLimit(144.f)), 30);
	TestEqual(TEXT("Frame rate cycles 30 back to 60"), FMath::RoundToInt(UPaxGameUserSettings::NextFrameRateLimit(30.f)), 60);
	TestTrue(TEXT("Frame rate accepts 144"), UPaxGameUserSettings::IsAllowedFrameRateLimit(144.f));
	TestFalse(TEXT("Frame rate rejects unsupported limits"), UPaxGameUserSettings::IsAllowedFrameRateLimit(75.f));
	TestTrue(TEXT("VSync stays enabled after validation"), Settings->IsVSyncEnabled());
	Settings->SetLanguage(9); Settings->SetTextScaleIndex(9); Settings->SetAiAggression(9); Settings->ValidateSettings();
	TestEqual(TEXT("Invalid language falls back to German"), Settings->GetLanguage(), 0);
	TestEqual(TEXT("Text scale index clamps to 150 percent"), Settings->GetTextScale(), 1.5f);
	TestEqual(TEXT("AI profile clamps to aggressive"), Settings->GetAiAggression(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignStartupGuardTest, "Pax.Campaign.Session.StartupGuard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignStartupGuardTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/StartupGuardTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString Marker = Directory / TEXT("PaxStartupGuard.ini");
	TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
	Settings->SetToDefaults();
	Settings->SetScreenResolution(FIntPoint(1920, 1080));
	Settings->SetFullscreenMode(EWindowMode::Fullscreen);
	Settings->SetOverallScalabilityLevel(3);
	Settings->SetFrameRateLimit(120.f);
	UGameUserSettings* PreviousSettings = GEngine ? UGameUserSettings::GetGameUserSettings() : nullptr;
	if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
	ON_SCOPE_EXIT
	{
		if (GEngine) { GEngine->GameUserSettings = PreviousSettings; }
		FPaxStartupGuard::ResetForTesting();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	};
	FPaxStartupGuard::ResetForTesting();
	FPaxStartupSnapshot Previous;
	Previous.Phase = TEXT("Starting");
	Previous.StartedAt = TEXT("2026-12-19 08:00:00");
	Previous.Resolution = TEXT("2560x1440");
	Previous.WindowMode = TEXT("Fullscreen");
	Previous.Quality = 4;
	Previous.FrameRate = 120.f;
	Previous.bVSync = false;
	Previous.RHI = TEXT("D3D12");
	Previous.Adapter = TEXT("Test GPU");
	Previous.Driver = TEXT("1.2.3");
	Previous.ConsecutiveAborts = 1;
	if (!TestTrue(TEXT("Test writes the leftover marker of an aborted start"), FPaxStartupGuard::WriteMarkerFile(Marker, Previous))) { return false; }
	FPaxStartupGuard::BeginStartupForTesting(Marker);
	if (!TestTrue(TEXT("A leftover marker raises an incident"), FPaxStartupGuard::HasPendingIncident())) { return false; }
	const FPaxStartupDiagnosis& Diagnosis = FPaxStartupGuard::GetDiagnosis();
	TestTrue(TEXT("The aborted start is recognized during initialization"), Diagnosis.bIncident && Diagnosis.bAbortedDuringStartup && !Diagnosis.bIncomplete);
	TestEqual(TEXT("Consecutive aborts increment"), Diagnosis.ConsecutiveAborts, 2);
	TestEqual(TEXT("The diagnosis keeps the last resolution"), Diagnosis.Previous.Resolution, FString(TEXT("2560x1440")));
	TestEqual(TEXT("The diagnosis keeps the last graphics system"), Diagnosis.Previous.RHI, FString(TEXT("D3D12")));
	TestTrue(TEXT("The diagnosis keeps the last graphics values"), Diagnosis.Previous.WindowMode == TEXT("Fullscreen") && Diagnosis.Previous.Quality == 4 && FMath::RoundToInt(Diagnosis.Previous.FrameRate) == 120);
	FPaxStartupSnapshot Current;
	if (!TestTrue(TEXT("The current run has a readable marker"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestEqual(TEXT("Current run starts in the Starting phase"), Current.Phase, FString(TEXT("Starting")));
	TestEqual(TEXT("Current run records the incremented abort count"), Current.ConsecutiveAborts, 2);
	TestEqual(TEXT("Current run captures the active resolution"), Current.Resolution, FString(TEXT("1920x1080")));
	FPaxStartupGuard::MarkReady();
	if (!TestTrue(TEXT("Ready marker is readable"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestEqual(TEXT("Advancing to the title keeps the marker"), Current.Phase, FString(TEXT("Ready")));
	TestEqual(TEXT("Advancing to the title keeps the abort count"), Current.ConsecutiveAborts, 2);
	FPaxStartupGuard::DismissIncident();
	TestFalse(TEXT("Normal start dismisses the offer for this run"), FPaxStartupGuard::HasPendingIncident());
	TestTrue(TEXT("Dismissing keeps the current run marker"), IFileManager::Get().FileExists(*Marker));
	FPaxStartupGuard::MarkCleanExit();
	TestFalse(TEXT("A clean exit removes the marker"), IFileManager::Get().FileExists(*Marker));
	TestFalse(TEXT("A clean exit ends the guard"), FPaxStartupGuard::IsActive());
	FPaxStartupGuard::BeginStartupForTesting(Marker);
	TestFalse(TEXT("No leftover marker means no incident"), FPaxStartupGuard::HasPendingIncident());
	if (!TestTrue(TEXT("Clean start marker exists"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestEqual(TEXT("Clean start resets the abort counter"), Current.ConsecutiveAborts, 0);
	TestEqual(TEXT("Clean start begins in Starting"), Current.Phase, FString(TEXT("Starting")));
	FPaxStartupGuard::ResetForTesting();
	TestTrue(TEXT("Simulated crash leaves the marker"), IFileManager::Get().FileExists(*Marker));
	FPaxStartupGuard::BeginStartupForTesting(Marker);
	TestTrue(TEXT("The simulated crash is detected on the next start"), FPaxStartupGuard::HasPendingIncident());
	TestEqual(TEXT("The first consecutive abort is counted"), FPaxStartupGuard::GetDiagnosis().ConsecutiveAborts, 1);
	FString Error;
	TestTrue(TEXT("Safe graphics mode applies successfully"), FPaxStartupGuard::AcceptSafeGraphicsMode(&Error));
	TestTrue(TEXT("Safe graphics mode uses the windowed 1280x720 preset"), Settings->GetFullscreenMode() == EWindowMode::Windowed
		&& Settings->GetScreenResolution() == FIntPoint(1280, 720) && Settings->GetOverallScalabilityLevel() == 0
		&& Settings->IsVSyncEnabled() && FMath::RoundToInt(Settings->GetFrameRateLimit()) == 60);
	TestEqual(TEXT("The safe preset is applied exactly once"), Settings->SafeGraphicsApplyCount, 1);
	TestEqual(TEXT("Accepting safe mode writes no saved preference file"), Settings->SaveCount, 0);
	TestTrue(TEXT("Safe graphics mode is marked active"), FPaxStartupGuard::IsSafeGraphicsModeActive());
	TestFalse(TEXT("Accepting safe mode closes the offer"), FPaxStartupGuard::HasPendingIncident());
	if (!TestTrue(TEXT("The safe run marker is readable"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestTrue(TEXT("The marker records the safe graphics preset"), Current.bSafeMode && Current.Resolution == TEXT("1280x720")
		&& Current.WindowMode == TEXT("Windowed") && Current.Quality == 0 && FMath::RoundToInt(Current.FrameRate) == 60);
	FPaxStartupGuard::MarkCleanExit();
	TestFalse(TEXT("Clean exit after safe mode removes the marker"), IFileManager::Get().FileExists(*Marker));
	if (!TestTrue(TEXT("Test writes a damaged marker"), FFileHelper::SaveStringToFile(TEXT("not-a-valid-marker"), *Marker))) { return false; }
	FPaxStartupGuard::BeginStartupForTesting(Marker);
	TestTrue(TEXT("A damaged leftover marker still raises an incident"), FPaxStartupGuard::HasPendingIncident());
	TestTrue(TEXT("A damaged marker is diagnosed as incomplete"), FPaxStartupGuard::GetDiagnosis().bIncomplete && FPaxStartupGuard::GetDiagnosis().ConsecutiveAborts == 1);
	FPaxStartupGuard::MarkCleanExit();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignStartupGuardPreEngineTest, "Pax.Campaign.Session.StartupGuardBeforeEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignStartupGuardPreEngineTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/StartupGuardTests")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString Marker = Directory / TEXT("PaxStartupGuard.ini");
	TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
	Settings->SetToDefaults();
	Settings->SetScreenResolution(FIntPoint(1920, 1080));
	Settings->SetFullscreenMode(EWindowMode::Fullscreen);
	Settings->SetOverallScalabilityLevel(3);
	Settings->SetFrameRateLimit(120.f);
	UEngine* const SavedEngine = GEngine;
	UGameUserSettings* PreviousSettings = SavedEngine ? UGameUserSettings::GetGameUserSettings() : nullptr;
	if (SavedEngine) { SavedEngine->GameUserSettings = Settings.Get(); }
	ON_SCOPE_EXIT
	{
		GEngine = SavedEngine;
		if (GEngine) { GEngine->GameUserSettings = PreviousSettings; }
		FPaxStartupGuard::ResetForTesting();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	};
	if (!TestNotNull(TEXT("An engine instance exists for the pre-engine simulation"), SavedEngine)) { return false; }
	FPaxStartupGuard::ResetForTesting();
	// Module initialization runs before GEngine exists; the guard must not dereference it.
	GEngine = nullptr;
	FPaxStartupGuard::BeginStartupForTesting(Marker);
	GEngine = SavedEngine;
	if (!TestTrue(TEXT("The startup guard runs before the engine exists"), FPaxStartupGuard::IsActive())) { return false; }
	TestFalse(TEXT("A clean pre-engine start raises no incident"), FPaxStartupGuard::HasPendingIncident());
	FPaxStartupSnapshot Current;
	if (!TestTrue(TEXT("Pre-engine start writes a readable marker"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestEqual(TEXT("Pre-engine start records the Starting phase"), Current.Phase, FString(TEXT("Starting")));
	TestTrue(TEXT("Pre-engine marker leaves the graphics block open"), Current.Resolution.IsEmpty() && Current.WindowMode.IsEmpty()
		&& Current.Quality == -1 && Current.FrameRate == 0.f && Current.ConsecutiveAborts == 0);
	FPaxStartupGuard::UpdateCurrentGraphics();
	if (!TestTrue(TEXT("The marker stays readable once the engine exists"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestTrue(TEXT("Later graphics capture fills the marker"), Current.Resolution == TEXT("1920x1080")
		&& Current.WindowMode == TEXT("Fullscreen") && Current.Quality == 3 && FMath::RoundToInt(Current.FrameRate) == 120);
	TestEqual(TEXT("Updating the graphics keeps the Starting phase"), Current.Phase, FString(TEXT("Starting")));
	FPaxStartupGuard::MarkCleanExit();
	TestFalse(TEXT("A clean exit before the title removes the marker"), IFileManager::Get().FileExists(*Marker));
	FPaxStartupSnapshot Previous;
	Previous.Phase = TEXT("Starting");
	Previous.Resolution = TEXT("2560x1440");
	if (!TestTrue(TEXT("Test writes the leftover marker of a pre-engine abort"), FPaxStartupGuard::WriteMarkerFile(Marker, Previous))) { return false; }
	GEngine = nullptr;
	FPaxStartupGuard::BeginStartupForTesting(Marker);
	GEngine = SavedEngine;
	TestTrue(TEXT("A pre-engine abort is detected on the next start"), FPaxStartupGuard::HasPendingIncident());
	TestEqual(TEXT("The pre-engine abort counter increments"), FPaxStartupGuard::GetDiagnosis().ConsecutiveAborts, 1);
	if (!TestTrue(TEXT("The restart writes its own marker before the engine exists"), FPaxStartupGuard::ReadMarkerFile(Marker, Current))) { return false; }
	TestTrue(TEXT("The restart marker stays at Starting with an open graphics block"), Current.Phase == TEXT("Starting")
		&& Current.ConsecutiveAborts == 1 && Current.Resolution.IsEmpty() && Current.Quality == -1);
	FPaxStartupGuard::MarkCleanExit();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignAuthorityTest, "Pax.Campaign.Session.OwnershipBoundary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignAuthorityTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	FPaxCampaignSetup Setup;
	if (!Session->NewCampaign(Setup)) { AddError(TEXT("Campaign could not start")); return false; }
	int32 ForeignPlanet = 0;
	for (const FPaxCampaignPlanet& Planet : Session->GetCampaign()->GetState().Planets)
	{
		if (Planet.OwnerEmpireId != Session->GetPlayerEmpireId() && Planet.OwnerEmpireId >= 0) { ForeignPlanet = Planet.Id; break; }
	}
	if (!TestTrue(TEXT("Fixture has an opposing colony"), ForeignPlanet > 0)) { return false; }
	const uint64 Before = Session->GetCampaign()->StateHash();
	FPaxCampaignCommand Forged;
	Forged.Kind = EPaxCampaignCommandKind::Building; Forged.EmpireId = 1;
	Forged.PlanetId = ForeignPlanet; Forged.DefinitionId = 1;
	TestFalse(TEXT("A claimed empire ID cannot build in another player's colony"), Session->SubmitCommand(Forged));
	TestEqual(TEXT("Rejected commands preserve complete state"), Session->GetCampaign()->StateHash(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignAutoPauseTest, "Pax.Campaign.Session.EventPause",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignAutoPauseTest::RunTest(const FString& Parameters)
{
	UPaxCampaignSubsystem* Session = TestCampaign();
	FPaxCampaignSetup Setup;
	if (!Session->NewCampaign(Setup)) { AddError(TEXT("Campaign could not start")); return false; }
	DisableEventPauses(Session);
	Session->SetAutoPause(static_cast<int32>(EPaxCampaignEventKind::BuildingCompleted), true);
	int32 Home = 0;
	for (const FPaxCampaignPlanet& Planet : Session->GetCampaign()->GetState().Planets)
	{
		if (Planet.OwnerEmpireId == Session->GetPlayerEmpireId()) { Home = Planet.Id; break; }
	}
	FPaxCampaignCommand Build; Build.Kind = EPaxCampaignCommandKind::Building;
	Build.PlanetId = Home; Build.DefinitionId = 1;
	if (!TestTrue(TEXT("A real build job is accepted"), Session->SubmitCommand(Build))) { return false; }
	Session->AdvanceForTesting(30.0);
	TestTrue(TEXT("The completion event pauses at its actual simulation step"), Session->IsPaused());
	TestTrue(TEXT("The event provides a readable pause reason"), !Session->GetPauseReason().IsEmpty());
	const uint64 PausedTick = Session->GetCampaign()->GetState().Tick;
	TestTrue(TEXT("Autopause stops the rest of a long frame"), PausedTick < 300);
	Session->SetMenuPaused(true); Session->AcknowledgeEventPause();
	TestTrue(TEXT("Acknowledging an event preserves an open menu pause"), Session->IsPaused());
	Session->SetMenuPaused(false); Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
	TestEqual(TEXT("Autopause discarded the unconsumed long-frame backlog"), Session->GetCampaign()->GetState().Tick, PausedTick + 1);
	return true;
}

// Runs the exact production frame tick inside a real standalone game world with
// a 60 s cold-start frame delta. The unbounded exact test clock is the
// before/control measurement of the legacy catch-up loop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignStartupFrameCatchUpTest, "Pax.Campaign.Session.StartupFrameCatchUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignStartupFrameCatchUpTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("Engine exists for the start-path fixture"), GEngine)) { return false; }
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	UWorld* PreviousWorld = GWorld;
	Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("PaxStartupFrameCatchUp")));
	UWorld* World = Instance->GetWorld();
	UPaxCampaignSubsystem* Session = World ? Instance->GetSubsystem<UPaxCampaignSubsystem>() : nullptr;
	const FString SaveDirectory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/StartupFrameCatchUp") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	if (Session) { Session->SetSaveDirectoryForTesting(SaveDirectory); }
	ON_SCOPE_EXIT
	{
		if (Instance.IsValid()) { Instance->Shutdown(); }
		if (World) { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }
		GWorld = PreviousWorld;
		IFileManager::Get().DeleteDirectory(*SaveDirectory, false, true);
	};
	if (!TestNotNull(TEXT("Standalone game world exists for the start path"), World)
		|| !TestTrue(TEXT("The start fixture is a real campaign world"), World->WorldType == EWorldType::Game)
		|| !TestNotNull(TEXT("Game-instance campaign subsystem exists for the start path"), Session)) { return false; }

	FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
	if (!TestTrue(TEXT("Campaign starts inside the real game world"), Session->NewCampaign(Setup))) { return false; }
	Session->SetAutoPauseMaskForTesting(0);
	Session->SetEmpireAIForTesting(1, false);
	const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
	if (!TestNotNull(TEXT("Deep unresearched goal exists for the start-path fixture"), Goal)) { return false; }
	FPaxCampaignCommand GoalCommand;
	GoalCommand.Kind = EPaxCampaignCommandKind::ResearchControl; GoalCommand.EmpireId = 0;
	GoalCommand.X = 3; GoalCommand.DefinitionId = Goal->Id;
	if (!TestTrue(TEXT("The start-path fixture accepts the unresearched research goal"),
		Session->ApplyAuthorityCommand(GoalCommand, 0).Ok())) { return false; }
	const auto* Empire = Session->GetCampaign()->FindEmpire(0);
	if (!TestTrue(TEXT("The goal chain starts its first prerequisite inside the game world"),
		Empire && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchTechId != 0)) { return false; }
	const int32 FirstStep = Empire->ResearchTechId;

	// Before/control: the previous unbounded AdvanceClock loop on a 60 s cold-start frame.
	UGameInstance* LegacyInstance = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* Legacy = NewObject<UPaxCampaignSubsystem>(LegacyInstance);
	Legacy->SetSaveDirectoryForTesting(SaveDirectory / TEXT("Legacy"));
	if (!TestTrue(TEXT("Legacy control campaign starts"), Legacy->NewCampaign(Setup))) { return false; }
	Legacy->SetAutoPauseMaskForTesting(0); Legacy->SetEmpireAIForTesting(1, false);
	if (!TestTrue(TEXT("Legacy control accepts the same research goal"),
		Legacy->ApplyAuthorityCommand(GoalCommand, 0).Ok())) { return false; }
	const uint64 LegacyTickBefore = Legacy->GetCampaign()->GetState().Tick;
	const double LegacyBegin = FPlatformTime::Seconds();
	Legacy->AdvanceForTesting(60.0);
	const double LegacyMs = (FPlatformTime::Seconds() - LegacyBegin) * 1000.0;
	const int32 LegacyTicks = static_cast<int32>(Legacy->GetCampaign()->GetState().Tick - LegacyTickBefore);

	const uint64 StartTick = Session->GetCampaign()->GetState().Tick;
	const double StartBegin = FPlatformTime::Seconds();
	Session->TickCampaignForTesting(60.f);
	const double StartMs = (FPlatformTime::Seconds() - StartBegin) * 1000.0;
	const int32 StartTicks = static_cast<int32>(Session->GetCampaign()->GetState().Tick - StartTick);
	AddInfo(FString::Printf(TEXT("StartupFrameCatchUp 60 s frame at 1x | hardened ticker: %d ticks in %.2f ms, remainder=%.4f | legacy uncapped control: %d ticks in %.2f ms"),
		StartTicks, StartMs, Session->GetClockRemainder(), LegacyTicks, LegacyMs));
	TestTrue(TEXT("The first cold-start frame still advances the simulation"), StartTicks > 0);
	TestTrue(TEXT("The cold-start frame runs at most MaxRealtimeCatchUpTicks ticks"),
		StartTicks <= UPaxCampaignSubsystem::MaxRealtimeCatchUpTicks);
	TestTrue(TEXT("The cold-start frame returns within the responsiveness budget"), StartMs < 250.0);
	TestTrue(TEXT("No whole-tick backlog survives the cold-start frame"),
		Session->GetClockRemainder() + 1.e-9 < FPaxCampaign::TickSeconds);
	TestTrue(TEXT("The unbounded legacy catch-up is far larger than the hardened frame"), LegacyTicks > StartTicks * 10);
	TestEqual(TEXT("The cold-start frame keeps the goal chain on its first step"),
		Session->GetCampaign()->FindEmpire(0)->ResearchTechId, FirstStep);

	// At 4x speed the frame delta alone would be ten ticks; the hard cap must
	// still hold and drop the excess whole ticks.
	Session->SetSpeed(4);
	const uint64 FastTick = Session->GetCampaign()->GetState().Tick;
	const double FastBegin = FPlatformTime::Seconds();
	Session->TickCampaignForTesting(60.f);
	const double FastMs = (FPlatformTime::Seconds() - FastBegin) * 1000.0;
	const int32 FastTicks = static_cast<int32>(Session->GetCampaign()->GetState().Tick - FastTick);
	AddInfo(FString::Printf(TEXT("StartupFrameCatchUp 60 s frame at 4x | hardened ticker: %d ticks in %.2f ms, remainder=%.4f"),
		FastTicks, FastMs, Session->GetClockRemainder()));
	TestEqual(TEXT("A long 4x frame is capped to MaxRealtimeCatchUpTicks"),
		FastTicks, static_cast<int32>(UPaxCampaignSubsystem::MaxRealtimeCatchUpTicks));
	TestTrue(TEXT("The 4x cold-start frame returns within the responsiveness budget"), FastMs < 250.0);
	TestTrue(TEXT("Excess 4x catch-up is dropped, not carried into the next frame"),
		Session->GetClockRemainder() + 1.e-9 < FPaxCampaign::TickSeconds);

	// Normal frames after the hitch must keep the clock and goal chain running.
	Session->SetSpeed(1);
	const auto* Running = Session->GetCampaign()->FindEmpire(0);
	const int32 NormalStep = Running ? Running->ResearchTechId : 0;
	const int64 WorkBefore = NormalStep != 0 ? Session->GetCampaign()->GetResearchWork(0, NormalStep) : 0;
	for (int32 Frame = 0; Frame < 60; ++Frame) { Session->TickCampaignForTesting(1.f / 60.f); }
	const auto* After = Session->GetCampaign()->FindEmpire(0);
	const bool bResearchAdvanced = NormalStep != 0 && (Session->GetCampaign()->HasTech(0, NormalStep)
		|| Session->GetCampaign()->GetResearchWork(0, NormalStep) > WorkBefore);
	TestTrue(TEXT("Normal frames after the long frame advance the active goal step"), bResearchAdvanced);
	TestTrue(TEXT("The stored goal keeps its chain after the long frame"),
		After && After->ResearchGoalTechId == Goal->Id && After->ResearchTechId != 0);
	return true;
}
