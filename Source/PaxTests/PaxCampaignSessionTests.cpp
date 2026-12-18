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
	FPaxCampaignSetup Setup;
	if (!TestTrue(TEXT("Campaign starts for the AI profile"), Session->NewCampaign(Setup))) { return false; }
	Session->SetAiAggression(7);
	TestEqual(TEXT("The subsystem clamps the profile"), Session->GetAiAggression(), 2);
	TestEqual(TEXT("The live domain uses the profile"), Session->GetCampaign()->GetAiAggression(), 2);
	Session->SetAiAggression(-3);
	TestEqual(TEXT("The lower bound is defensive"), Session->GetCampaign()->GetAiAggression(), 0);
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
	TestTrue(TEXT("VSync stays enabled after validation"), Settings->IsVSyncEnabled());
	Settings->SetLanguage(9); Settings->SetTextScaleIndex(9); Settings->SetAiAggression(9); Settings->ValidateSettings();
	TestEqual(TEXT("Invalid language falls back to German"), Settings->GetLanguage(), 0);
	TestEqual(TEXT("Text scale index clamps to 150 percent"), Settings->GetTextScale(), 1.5f);
	TestEqual(TEXT("AI profile clamps to aggressive"), Settings->GetAiAggression(), 2);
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
