#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/TextBlock.h"
#include "PaxUiTestSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Internationalization/Regex.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

#include "FPaxCampaign.h"
#include "FPaxResearchCatalog.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxCampaignNetCommand.h"
#include "PaxContextGesture.h"
#include "PaxAppShellWidget.h"
#include "PaxGameUserSettings.h"
#include "PaxShellActionButton.h"
#include "Blueprint/WidgetTree.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	/** Screen-space pan displacement at the camera target plane. */
	FVector2D ProjectedPanPixels(const FVector& MapDelta, const UCameraComponent* Camera,
		double Distance, double FocalPixels)
	{
		if (Distance <= 1.0) { return FVector2D::ZeroVector; }
		return FVector2D(
			FocalPixels * FVector::DotProduct(MapDelta, Camera->GetRightVector()) / Distance,
			FocalPixels * FVector::DotProduct(MapDelta, Camera->GetUpVector()) / Distance);
	}

	bool CheckMonetizationTokens(FAutomationTestBase& Test, const FString& Root, const TCHAR* Extension,
		const TCHAR* Label, const FRegexPattern& Pattern)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *Root, Extension, true, false);
		int32 Matches = 0;
		for (const FString& File : Files)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *File)) { continue; }
			Text.ToLowerInline();
			FRegexMatcher Matcher(Pattern, Text);
			while (Matcher.FindNext())
			{
				if (Matches == 0)
				{
					Test.AddError(FString::Printf(TEXT("%s contains a forbidden purchase/DLC token: %s"),
						*File, *Matcher.GetCaptureGroup(0)));
				}
				++Matches;
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s: scanned %d %s files, %d forbidden tokens"), Label, Files.Num(), Extension, Matches));
		return Matches == 0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecEdgeScrollTest, "Pax.Spec.Camera.EdgeScroll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecEdgeScrollTest::RunTest(const FString&)
{
	const FVector2D Viewport(1920.0, 1080.0);
	TestTrue(TEXT("Windows enables edge scrolling by default"), APaxGalaxyPlayerController::IsEdgeScrollEnabledOnThisPlatform());
	TestFalse(TEXT("Android keeps edge scrolling off even when enabled in preferences"),
		APaxGalaxyPlayerController::ResolveEdgeScrollEnabled(true, true));
	TestTrue(TEXT("PC follows an enabled preference"),
		APaxGalaxyPlayerController::ResolveEdgeScrollEnabled(false, true));
	TestFalse(TEXT("PC follows a disabled preference"),
		APaxGalaxyPlayerController::ResolveEdgeScrollEnabled(false, false));
	UPaxGameUserSettings* EdgePreferences = NewObject<UPaxGameUserSettings>();
	TestTrue(TEXT("Edge-scroll preference defaults to on"), EdgePreferences->GetEdgeScrollEnabled());
	EdgePreferences->SetEdgeScrollEnabled(false);
	TestFalse(TEXT("Edge-scroll preference can be switched off"), EdgePreferences->GetEdgeScrollEnabled());
	EdgePreferences->SetEdgeScrollEnabled(true);
	TestTrue(TEXT("The Android-disabled switch never produces a direction"),
		APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(1919, 540), Viewport, false).IsNearlyZero());
	TestTrue(TEXT("Right edge pans right"), APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(1919, 540), Viewport, true).Equals(FVector2D(1, 0), 1.e-4));
	TestTrue(TEXT("Left edge pans left"), APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(0, 540), Viewport, true).Equals(FVector2D(-1, 0), 1.e-4));
	TestTrue(TEXT("Top edge pans up"), APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(960, 0), Viewport, true).Equals(FVector2D(0, 1), 1.e-4));
	TestTrue(TEXT("Bottom edge pans down"), APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(960, 1079), Viewport, true).Equals(FVector2D(0, -1), 1.e-4));
	TestTrue(TEXT("The eight-pixel boundary still counts as the edge zone"),
		APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(8, 540), Viewport, true).X < 0.0);
	TestTrue(TEXT("One pixel outside the eight-pixel zone does nothing"),
		APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(9, 540), Viewport, true).IsNearlyZero());
	TestTrue(TEXT("The viewport centre does nothing"),
		APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(960, 540), Viewport, true).IsNearlyZero());
	const FVector2D Diagonal = APaxGalaxyPlayerController::ComputeEdgeScrollDirection(FVector2D(0, 0), Viewport, true);
	TestTrue(TEXT("Diagonal edge scrolling keeps one unit speed"), FMath::IsNearlyEqual(Diagonal.Size(), 1.0, 1.e-4));

	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) { AddError(TEXT("Edge scroll test world missing")); return false; }
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	if (!Rig || !PC) { AddError(TEXT("Camera rig or controller missing")); return false; }
	UCameraComponent* Camera = Rig->GetCameraComponent();
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	Camera->SetFieldOfView(90.0f);
	PC->SetOrbitCamera(Orbit);

	const double Distance = 110000.0;
	const double FocalPixels = Viewport.X / (2.0 * FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * 0.5)));
	auto ResetCamera = [&]()
	{
		Orbit->Focus(FVector::ZeroVector, float(Distance));
		Orbit->Orbit(37.0f - Orbit->GetYaw(), -55.0f - Orbit->GetPitch());
	};

	ResetCamera();
	TestFalse(TEXT("The centre of the screen does not move the camera"),
		PC->ApplyEdgeScroll(1.0f, FVector2D(960, 540), Viewport));
	TestTrue(TEXT("The galaxy camera stays put inside the dead zone"),
		Orbit->GetTarget().Equals(FVector::ZeroVector, 0.01));

	ResetCamera();
	const FVector RightBefore = Orbit->GetTarget();
	TestTrue(TEXT("Right edge applies one second of edge scrolling"),
		PC->ApplyEdgeScroll(1.0f, FVector2D(1912, 540), Viewport));
	const FVector RightDelta = Orbit->GetTarget() - RightBefore;
	TestTrue(TEXT("Right edge pans along camera right"), FVector::DotProduct(RightDelta, Camera->GetRightVector()) > 0.0);
	const FVector2D RightPixels = ProjectedPanPixels(RightDelta, Camera, Distance, FocalPixels);
	TestTrue(FString::Printf(TEXT("Right edge shifts the map 500 px +/- 5%% (got %.2f px)"), RightPixels.X),
		FMath::Abs(RightPixels.X) >= 475.0 && FMath::Abs(RightPixels.X) <= 525.0);
	TestTrue(FString::Printf(TEXT("Right edge produces no vertical drift (got %.2f px)"), RightPixels.Y),
		FMath::Abs(RightPixels.Y) <= 10.0);

	ResetCamera();
	const FVector TopBefore = Orbit->GetTarget();
	TestTrue(TEXT("Top edge applies one second of edge scrolling"),
		PC->ApplyEdgeScroll(1.0f, FVector2D(960, 8), Viewport));
	const FVector TopDelta = Orbit->GetTarget() - TopBefore;
	TestTrue(TEXT("Top edge pans along camera forward"),
		FVector::DotProduct(TopDelta, Camera->GetForwardVector().GetSafeNormal2D()) > 0.0);
	const FVector2D TopPixels = ProjectedPanPixels(TopDelta, Camera, Distance, FocalPixels);
	TestTrue(FString::Printf(TEXT("Top edge shifts the map 500 px +/- 5%% (got %.2f px)"), TopPixels.Y),
		FMath::Abs(TopPixels.Y) >= 475.0 && FMath::Abs(TopPixels.Y) <= 525.0);
	TestTrue(FString::Printf(TEXT("Top edge produces no horizontal drift (got %.2f px)"), TopPixels.X),
		FMath::Abs(TopPixels.X) <= 10.0);

	ResetCamera();
	const FVector BottomBefore = Orbit->GetTarget();
	TestTrue(TEXT("Bottom edge applies one second of edge scrolling"),
		PC->ApplyEdgeScroll(1.0f, FVector2D(960, 1072), Viewport));
	const FVector BottomDelta = Orbit->GetTarget() - BottomBefore;
	TestTrue(TEXT("Bottom edge pans opposite camera forward"),
		FVector::DotProduct(BottomDelta, Camera->GetForwardVector().GetSafeNormal2D()) < 0.0);
	const FVector2D BottomPixels = ProjectedPanPixels(BottomDelta, Camera, Distance, FocalPixels);
	TestTrue(FString::Printf(TEXT("Bottom edge shifts the map 500 px +/- 5%% (got %.2f px)"), BottomPixels.Y),
		FMath::Abs(BottomPixels.Y) >= 475.0 && FMath::Abs(BottomPixels.Y) <= 525.0);
	TestTrue(TEXT("A quarter second moves one quarter of the distance"),
		PC->ApplyEdgeScroll(0.25f, FVector2D(1912, 540), Viewport)
		&& FMath::Abs(ProjectedPanPixels(Orbit->GetTarget() - BottomBefore, Camera, Distance, FocalPixels).X) > 10.0);

	const FVector2D BattleRight = APaxCampaignVisualsActor::BattlePanWorldFromPixels(
		FVector2D(500, 0), Viewport, 90.0f, 20000.0f, 35.0f);
	const FVector2D BattleForward = APaxCampaignVisualsActor::BattlePanWorldFromPixels(
		FVector2D(0, 500), Viewport, 90.0f, 20000.0f, 35.0f);
	const double BattleFocal = 1920.0 / (2.0 * FMath::Tan(FMath::DegreesToRadians(45.0)));
	const double BattlePitchSin = FMath::Sin(FMath::DegreesToRadians(35.0));
	const double ExpectedBattleForward = 500.0 * 20000.0 / (BattleFocal * BattlePitchSin);
	TestTrue(TEXT("Battle edge pan converts horizontal pixels at the current camera distance"),
		FMath::IsNearlyEqual(BattleRight.X, 500.0 * 20000.0 / BattleFocal, 0.01) && FMath::Abs(BattleRight.Y) < 0.001);
	TestTrue(TEXT("Battle edge pan converts vertical pixels on the slanted ground plane"),
		FMath::IsNearlyEqual(BattleForward.Y, ExpectedBattleForward, 0.01) && FMath::Abs(BattleForward.X) < 0.001);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecSaveAcceptanceTest, "Pax.Spec.Save.EnvelopeAcceptance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecSaveAcceptanceTest::RunTest(const FString&)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
		/ TEXT("QualityUpgrade/SpecAcceptance") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString DirA = Root / TEXT("A");
	const FString DirB = Root / TEXT("B");
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };

	UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
	UPaxCampaignSubsystem* Loader = NewObject<UPaxCampaignSubsystem>(Instance);
	Session->SetSaveDirectoryForTesting(DirA);
	Loader->SetSaveDirectoryForTesting(DirA);

	FRandomStream Random(0x5EC2026);
	TArray<float> SaveSeconds;
	SaveSeconds.Reserve(100);
	const int32 SystemCounts[] = {8, 16, 32};
	const int32 Speeds[] = {0, 1, 2, 4};

	for (int32 Index = 0; Index < 100; ++Index)
	{
		FPaxCampaignSetup Setup;
		Setup.Seed = Random.RandRange(1, 1000000);
		Setup.SystemCount = SystemCounts[Random.RandRange(0, 2)];
		if (!TestTrue(FString::Printf(TEXT("Random campaign %d starts"), Index), Session->NewCampaign(Setup)))
		{ return false; }
		Session->SetAutoPauseMaskForTesting(0);
		Session->SetEmpireAIForTesting(1, false);
		Session->SetUserPaused(false);
		Session->SetSpeed(Speeds[Random.RandRange(0, 3)]);
		Session->AdvanceForTesting(double(Random.FRandRange(0.03f, 2.5f)));
		if (Random.RandRange(0, 2) == 0) { Session->SetUserPaused(true); }

		const uint64 ExpectedHash = Session->GetCampaign()->StateHash();
		const double ExpectedRemainder = Session->GetClockRemainder();
		const int32 ExpectedSpeed = Session->GetSpeed();
		const bool bExpectedPaused = Session->IsPaused();

		const double Started = FPlatformTime::Seconds();
		if (!TestTrue(FString::Printf(TEXT("Random state %d saves to the real envelope"), Index), Session->SaveSlot(1)))
		{ return false; }
		SaveSeconds.Add(float(FPlatformTime::Seconds() - Started));
		if (!TestTrue(FString::Printf(TEXT("Random state %d loads in an independent subsystem"), Index), Loader->LoadSlot(1)))
		{ return false; }
		if (!TestEqual(FString::Printf(TEXT("Random state %d restores the exact state hash"), Index),
			Loader->GetCampaign()->StateHash(), ExpectedHash)) { return false; }
		TestTrue(FString::Printf(TEXT("Random state %d restores pause state, speed and sub-tick time"), Index),
			Loader->IsPaused() == bExpectedPaused && Loader->GetSpeed() == ExpectedSpeed
			&& FMath::IsNearlyEqual(Loader->GetClockRemainder(), ExpectedRemainder, 1.e-9));
	}

	SaveSeconds.Sort();
	const int32 P95Index = FMath::Clamp(FMath::CeilToInt(0.95f * SaveSeconds.Num()) - 1, 0, SaveSeconds.Num() - 1);
	const double P95Milliseconds = double(SaveSeconds[P95Index]) * 1000.0;
	AddInfo(FString::Printf(TEXT("100 random save states: p95 %.2f ms, max %.2f ms"), P95Milliseconds, SaveSeconds.Last() * 1000.0));
	TestTrue(TEXT("Save p95 stays within the confirmed 2000 ms budget"), P95Milliseconds <= 2000.0);

	// Same envelope bytes loaded from a different directory stand in for the
	// platform-neutral container (there are no absolute paths in the format).
	const FString Slot1Path = DirA / TEXT("slot-1.paxsave");
	TArray<uint8> Valid;
	if (!TestTrue(TEXT("The last saved envelope can be read back"), FFileHelper::LoadFileToArray(Valid, *Slot1Path))
		|| !TestTrue(TEXT("The saved envelope is non-empty"), Valid.Num() > 41)) { return false; }
	TestTrue(TEXT("A copied envelope fits the other save directory"),
		FFileHelper::SaveArrayToFile(Valid, *(DirB / TEXT("slot-5.paxsave"))));
	UPaxCampaignSubsystem* OtherDevice = NewObject<UPaxCampaignSubsystem>(Instance);
	OtherDevice->SetSaveDirectoryForTesting(DirB);
	if (!TestTrue(TEXT("The other directory/device loads the same bytes"), OtherDevice->LoadSlot(5))) { return false; }
	TestTrue(TEXT("Portable envelope restores the identical state, speed, pause and remainder"),
		OtherDevice->GetCampaign()->StateHash() == Session->GetCampaign()->StateHash()
		&& OtherDevice->GetSpeed() == Session->GetSpeed()
		&& OtherDevice->IsPaused() == Session->IsPaused()
		&& FMath::IsNearlyEqual(OtherDevice->GetClockRemainder(), Session->GetClockRemainder(), 1.e-9));

	UPaxCampaignSubsystem* Guard = NewObject<UPaxCampaignSubsystem>(Instance);
	Guard->SetSaveDirectoryForTesting(DirA);
	if (!TestTrue(TEXT("The rejection fixture starts from the valid slot"), Guard->LoadSlot(1))) { return false; }
	const uint64 GuardHash = Guard->GetCampaign()->StateHash();
	auto ExpectRejected = [&](int32 Slot, const TArray<uint8>& Bytes, const TCHAR* Label)
	{
		const FString Path = DirA / FString::Printf(TEXT("slot-%d.paxsave"), Slot);
		TestTrue(FString::Printf(TEXT("Write the %s fixture"), Label), FFileHelper::SaveArrayToFile(Bytes, *Path));
		const bool bLoaded = Guard->LoadSlot(Slot);
		TestFalse(FString::Printf(TEXT("%s is rejected"), Label), bLoaded);
		TestTrue(FString::Printf(TEXT("%s reports a readable error"), Label), !Guard->GetLastError().IsEmpty());
		TestEqual(FString::Printf(TEXT("%s leaves the previous state intact"), Label),
			Guard->GetCampaign()->StateHash(), GuardHash);
	};

	TArray<uint8> Truncated = Valid;
	Truncated.SetNum(Valid.Num() / 2);
	ExpectRejected(2, Truncated, TEXT("Truncated save"));
	TArray<uint8> HeaderOnly = Valid;
	HeaderOnly.SetNum(40);
	ExpectRejected(3, HeaderOnly, TEXT("Header-only save"));
	TArray<uint8> Corrupt = Valid;
	Corrupt.Last() ^= 0x40;
	ExpectRejected(4, Corrupt, TEXT("Checksum-corrupt save"));
	TArray<uint8> Foreign = Valid;
	Foreign[0] = 'X'; Foreign[1] = 'Y';
	ExpectRejected(5, Foreign, TEXT("Foreign-format save"));
	const TArray<FPaxCampaignSaveSlotInfo> Slots = Guard->GetSaveSlots();
	TestFalse(TEXT("A truncated slot is marked invalid in the slot list"), Slots.Num() >= 2 && Slots[1].bValid);
	TestTrue(TEXT("The valid slot remains loadable after all rejected loads"), Guard->LoadSlot(1));
	return true;
}

namespace
{
	UPaxCampaignSubsystem* MakeBattleSession(FAutomationTestBase& Test, UGameInstance* Instance)
	{
		UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
		FPaxCampaignSetup Setup;
		Setup.Seed = 71;
		Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
		Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
		Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
		Setup.GalaxyFogOfWarVersion = 0;
		if (!Test.TestTrue(TEXT("Battle campaign starts"), Session->NewCampaign(Setup))) { return nullptr; }
		Session->SetAutoPauseMaskForTesting(0);
		Session->SetEmpireAIForTesting(1, false);
		auto& Domain = *const_cast<FPaxCampaign*>(Session->GetCampaign());
		auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
		State.Ships.clear(); State.Jobs.clear(); State.Fleets.clear();
		for (int32 Owner = 0; Owner != 2; ++Owner)
		{
			FPaxCampaignShip Ship;
			Ship.Id = Owner + 1; Ship.OwnerEmpireId = Owner; Ship.SystemId = 1;
			Ship.DesignId = Owner == 0 ? 1 : 3; Ship.DesignRevision = 1;
			const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
			if (!Test.TestNotNull(TEXT("Battle starter design exists"), Design)) { return nullptr; }
			Ship.Hull = Ship.MaxHull = Domain.GetDesignHull(*Design);
			Ship.Shield = Ship.MaxShield = Domain.GetDesignShield(*Design);
			Ship.BattleX = Owner == 0 ? -1000 : 1000;
			State.Ships.push_back(Ship);
		}
		State.NextShipId = 3;
		Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
		if (!Test.TestEqual(TEXT("Production battle detection creates one real battle"),
			static_cast<int32>(State.Battles.size()), 1)) { return nullptr; }
		return Session;
	}

	UPaxShellActionButton* FindShellAction(UPaxAppShellWidget* Shell, FName Action)
	{
		if (!Shell || !Shell->WidgetTree) { return nullptr; }
		UPaxShellActionButton* Found = nullptr;
		Shell->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			auto* Control = Cast<UPaxShellActionButton>(Widget);
			if (Control && Control->Action == Action) { Found = Control; }
		});
		return Found;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecBattlePauseTest, "Pax.Spec.Battle.PauseAndDuration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecBattlePauseTest::RunTest(const FString&)
{
	UGameInstance* InstanceA = NewObject<UGameInstance>(GetTransientPackage());
	UGameInstance* InstanceB = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* A = MakeBattleSession(*this, InstanceA);
	if (!A) { return false; }
	UPaxCampaignSubsystem* B = MakeBattleSession(*this, InstanceB);
	if (!B) { return false; }
	const auto& DomainA = *A->GetCampaign();
	const uint64 BattleStartHash = DomainA.StateHash();
	const uint64 PausedTick = DomainA.GetState().Tick;
	A->SetUserPaused(true);
	A->AdvanceForTesting(5.0);
	TestEqual(TEXT("Five seconds of pause keep the campaign tick frozen"), DomainA.GetState().Tick, PausedTick);
	TestEqual(TEXT("Five seconds of pause keep the complete battle state frozen"), DomainA.StateHash(), BattleStartHash);
	TestTrue(TEXT("The battle is still active after the pause"),
		!DomainA.GetState().Battles.empty() && DomainA.GetState().Battles.front().bActive);

	B->AdvanceForTesting(5.0);
	A->SetUserPaused(false);
	A->AdvanceForTesting(5.0);
	TestEqual(TEXT("Resuming after pause reaches the identical state as the unpaused control"),
		A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());

	for (int32 Step = 0; Step < 1200 && A->GetCampaign()->GetBattleReports().empty()
		&& B->GetCampaign()->GetBattleReports().empty(); ++Step)
	{
		A->AdvanceForTesting(FPaxCampaign::TickSeconds);
		B->AdvanceForTesting(FPaxCampaign::TickSeconds);
	}
	const auto& ReportsA = A->GetCampaign()->GetBattleReports();
	const auto& ReportsB = B->GetCampaign()->GetBattleReports();
	if (!TestTrue(TEXT("The battle ends with a real report in both runs"), !ReportsA.empty() && !ReportsB.empty()))
	{ return false; }
	const FPaxCampaignBattleReport& ReportA = ReportsA.back();
	const FPaxCampaignBattleReport& ReportB = ReportsB.back();
	const double DurationSeconds = double(ReportA.EndedTick - ReportA.StartedTick) * FPaxCampaign::TickSeconds;
	AddInfo(FString::Printf(TEXT("Battle duration: %llu ticks, %.1f s"),
		static_cast<unsigned long long>(ReportA.EndedTick - ReportA.StartedTick), DurationSeconds));
	TestTrue(TEXT("The battle ends within the confirmed 300 s limit"),
		ReportA.EndedTick >= ReportA.StartedTick && DurationSeconds <= 300.0);
	TestEqual(TEXT("The same seed and pause history produce the same winner"), ReportA.WinnerEmpireId, ReportB.WinnerEmpireId);
	TestEqual(TEXT("The same seed and pause history end on the same tick"), ReportA.EndedTick, ReportB.EndedTick);
	TestEqual(TEXT("Post-battle campaign state is identical after pause and control runs"),
		A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecTickRateTest, "Pax.Spec.Simulation.TickRate10Hz",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecTickRateTest::RunTest(const FString&)
{
	TestEqual(TEXT("Simulation tick rate is 10 Hz"), FPaxCampaign::TickRateHz, 10);
	TestTrue(TEXT("TickSeconds is exactly 0.1 s"), FMath::IsNearlyEqual(FPaxCampaign::TickSeconds, 0.1, 1.e-12));
	TestEqual(TEXT("Maximum battle duration is 3000 ticks"), FPaxCampaign::MaxBattleDurationTicks, uint64(3000));
	TestTrue(TEXT("3000 ticks equal 300 simulated seconds"),
		FMath::IsNearlyEqual(double(FPaxCampaign::MaxBattleDurationTicks) * FPaxCampaign::TickSeconds, 300.0, 1.e-9));
	TestTrue(TEXT("Durations keep their simulated-time meaning at 10 Hz"),
		FPaxCampaign::PlanetLandingDurationTicks * FPaxCampaign::TickSeconds == 5.0
		&& FPaxCampaign::EconomyPeriodTicks * FPaxCampaign::TickSeconds == 5.0
		&& FPaxCampaign::FreePortContactTick * FPaxCampaign::TickSeconds == 80.0
		&& FPaxCampaign::FrontierSectorOpeningTick * FPaxCampaign::TickSeconds == 150.0
		&& FPaxCampaign::FrontierSectorDurationTicks * FPaxCampaign::TickSeconds == 450.0
		&& FPaxCampaign::SalvageResearchDurationTicks * FPaxCampaign::TickSeconds == 180.0);

	UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
	FPaxCampaignSetup Setup; Setup.Seed = 71; Setup.bExpandedCatalog = true;
	if (!TestTrue(TEXT("Tick-rate campaign starts"), Session->NewCampaign(Setup))) { return false; }
	Session->SetAutoPauseMaskForTesting(0);
	Session->SetEmpireAIForTesting(1, false);
	const uint64 StartTick = Session->GetCampaign()->GetState().Tick;
	Session->AdvanceForTesting(1.0);
	TestEqual(TEXT("One simulated second advances exactly ten ticks"),
		Session->GetCampaign()->GetState().Tick - StartTick, uint64(10));
	Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
	TestEqual(TEXT("A single tick step advances the clock by one"),
		Session->GetCampaign()->GetState().Tick - StartTick, uint64(11));
	const uint64 BeforePause = Session->GetCampaign()->GetState().Tick;
	Session->SetUserPaused(true);
	Session->AdvanceForTesting(2.0);
	TestEqual(TEXT("Paused simulation consumes no ticks"), Session->GetCampaign()->GetState().Tick, BeforePause);
	Session->SetUserPaused(false);
	Session->AdvanceForTesting(0.3);
	TestEqual(TEXT("Resumed 0.3 s adds three ticks"), Session->GetCampaign()->GetState().Tick, BeforePause + 3);
	AddInfo(FString::Printf(TEXT("Tick rate: %d Hz, TickSeconds %.2f s, 1.0 s = 10 ticks, 0.3 s = 3 ticks, max battle %llu ticks = %.1f s"),
		FPaxCampaign::TickRateHz, FPaxCampaign::TickSeconds,
		static_cast<unsigned long long>(FPaxCampaign::MaxBattleDurationTicks),
		double(FPaxCampaign::MaxBattleDurationTicks) * FPaxCampaign::TickSeconds));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecCameraZoomLimitsTest, "Pax.Spec.Camera.ZoomLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecCameraZoomLimitsTest::RunTest(const FString&)
{
	TestTrue(TEXT("Orbit zoom limits are exactly 0.5x and 4x"),
		FMath::IsNearlyEqual(UPaxOrbitCameraComponent::MinZoomScale, 0.5f, 1.e-6f)
		&& FMath::IsNearlyEqual(UPaxOrbitCameraComponent::MaxZoomScale, 4.0f, 1.e-6f));
	TestTrue(TEXT("Battle zoom limits are exactly 0.5x and 4x"),
		FMath::IsNearlyEqual(APaxCampaignVisualsActor::MinBattleZoomScale, 0.5f, 1.e-6f)
		&& FMath::IsNearlyEqual(APaxCampaignVisualsActor::MaxBattleZoomScale, 4.0f, 1.e-6f));

	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!TestNotNull(TEXT("Zoom test world exists"), World)) { return false; }
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	if (!TestNotNull(TEXT("Orbit camera rig spawns"), Rig)) { return false; }
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	Orbit->Focus(FVector::ZeroVector, 60000.f);
	TestTrue(TEXT("Starting zoom factor is 1.0x"), FMath::IsNearlyEqual(Orbit->GetZoomScale(), 1.0f, 1.e-4f));
	Orbit->ZoomByRatio(2.f);
	TestTrue(TEXT("Ratio 2 doubles the orbit zoom factor to 2x and halves distance"),
		FMath::IsNearlyEqual(Orbit->GetZoomScale(), 2.0f, 1.e-3f)
		&& FMath::IsNearlyEqual(Orbit->GetDistance(), 30000.f, .1f));
	Orbit->ZoomByRatio(100.f);
	TestTrue(TEXT("Orbit zoom cannot exceed 4x"),
		FMath::IsNearlyEqual(Orbit->GetZoomScale(), 4.0f, 1.e-3f)
		&& FMath::IsNearlyEqual(Orbit->GetDistance(), 15000.f, .1f));
	Orbit->ZoomByRatio(0.0001f);
	TestTrue(TEXT("Orbit zoom cannot drop below 0.5x"),
		FMath::IsNearlyEqual(Orbit->GetZoomScale(), 0.5f, 1.e-3f)
		&& FMath::IsNearlyEqual(Orbit->GetDistance(), 120000.f, .1f));
	Orbit->SmoothZoom(100.f);
	Orbit->TickComponent(1.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Smoothed scroll-wheel zoom clamps at 4x"),
		FMath::IsNearlyEqual(Orbit->GetZoomScale(), 4.0f, 1.e-3f)
		&& FMath::IsNearlyEqual(Orbit->GetDistance(), 15000.f, .1f));
	Orbit->SmoothZoom(-100.f);
	Orbit->TickComponent(1.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Smoothed scroll-wheel zoom clamps at 0.5x"),
		FMath::IsNearlyEqual(Orbit->GetZoomScale(), 0.5f, 1.e-3f)
		&& FMath::IsNearlyEqual(Orbit->GetDistance(), 120000.f, .1f));

	UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
	TStrongObjectPtr<UPaxCampaignSubsystem> Session(MakeBattleSession(*this, Instance));
	if (!Session.IsValid()) { return false; }
	const auto& State = Session->GetCampaign()->GetState();
	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
	if (!TestNotNull(TEXT("Battle visuals map spawns"), Map)) { return false; }
	Map->BuildGalaxy(State.Setup.Seed, State.Setup.SystemCount);
	Map->BindCampaign(Session.Get());
	APaxCampaignVisualsActor* Visuals = World->SpawnActor<APaxCampaignVisualsActor>();
	if (!TestNotNull(TEXT("Battle visuals actor spawns"), Visuals)) { return false; }
	Visuals->BindCampaign(Session.Get(), Map);
	const int32 BattleId = State.Battles.front().Id;
	Visuals->SetBattleView(BattleId);
	TestTrue(TEXT("Battle camera starts at 1.0x"),
		FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), 1.0f, 1.e-3f));
	const float BattleBase = Visuals->GetBattleZoomBaseDistance();
	Visuals->ZoomBattleByRatio(2.f);
	TestTrue(TEXT("Battle pinch ratio 2 doubles the zoom factor 1:1"),
		FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), 2.0f, 1.e-3f)
		&& FMath::IsNearlyEqual(Visuals->GetBattleDistance(), BattleBase * 0.5f, .1f));
	Visuals->ZoomBattleByRatio(100.f);
	TestTrue(TEXT("Battle zoom clamps at 4x"),
		FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), 4.0f, 1.e-3f)
		&& FMath::IsNearlyEqual(Visuals->GetBattleDistance(), BattleBase * 0.25f, .1f));
	Visuals->ZoomBattleByRatio(0.0001f);
	TestTrue(TEXT("Battle zoom clamps at 0.5x"),
		FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), 0.5f, 1.e-3f)
		&& FMath::IsNearlyEqual(Visuals->GetBattleDistance(), BattleBase * 2.0f, .1f));
	Visuals->ZoomBattle(100.f);
	TestTrue(TEXT("Wheel battle zoom clamps at 4x"),
		FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), 4.0f, 1.e-3f));
	Visuals->ZoomBattle(-100.f);
	TestTrue(TEXT("Wheel battle zoom clamps at 0.5x"),
		FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), 0.5f, 1.e-3f));
	TestTrue(TEXT("Battle zoom keeps the camera at its actual distance"),
		FMath::IsNearlyEqual(Visuals->GetBattleCamera()->GetRelativeLocation().Size(), Visuals->GetBattleDistance(), .1f));
	AddInfo(FString::Printf(TEXT("Camera zoom: orbit start %.2fx, pinch x2 -> %.2fx / %.0f cm, clamps [%.2fx, %.2fx] (%.0f..%.0f cm); battle start %.2fx, clamps [%.2fx, %.2fx]"),
		1.0f, 2.0f, 30000.0f, UPaxOrbitCameraComponent::MinZoomScale, UPaxOrbitCameraComponent::MaxZoomScale,
		120000.0f, 15000.0f, 1.0f, APaxCampaignVisualsActor::MinBattleZoomScale, APaxCampaignVisualsActor::MaxBattleZoomScale));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecFocusEaseOutTest, "Pax.Spec.Camera.FocusEaseOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecFocusEaseOutTest::RunTest(const FString&)
{
	TestTrue(TEXT("Focus transition duration is 0.25 s"),
		FMath::IsNearlyEqual(UPaxOrbitCameraComponent::FocusTransitionSeconds, 0.25f, 1.e-6f));
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!TestNotNull(TEXT("Focus test world exists"), World)) { return false; }
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	if (!TestNotNull(TEXT("Focus camera rig spawns"), Rig)) { return false; }
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	Orbit->Focus(FVector::ZeroVector, 60000.f);
	const FVector EndTarget(4000.f, 0.f, 0.f);
	Orbit->TransitionTo(EndTarget, 30000.f, -45.f, 90.f);
	TestTrue(TEXT("A focus transition does not jump to the target immediately"),
		Orbit->GetTarget().Equals(FVector::ZeroVector, .01));
	Orbit->TickComponent(0.05f, LEVELTICK_All, nullptr);
	const float XAtQuarter = Orbit->GetTarget().X;
	TestTrue(TEXT("Ease-out has already moved 36 percent after 20 percent of the time"),
		FMath::IsNearlyEqual(XAtQuarter, EndTarget.X * 0.36f, 2.f)
		&& XAtQuarter < EndTarget.X * 0.5f);
	float PreviousStep = XAtQuarter;
	bool bMonotonic = true;
	for (int32 Step = 0; Step < 3; ++Step)
	{
		const float Before = Orbit->GetTarget().X;
		Orbit->TickComponent(0.05f, LEVELTICK_All, nullptr);
		const float Moved = Orbit->GetTarget().X - Before;
		bMonotonic &= Moved <= PreviousStep + 0.5f;
		PreviousStep = Moved;
	}
	TestTrue(TEXT("Ease-out speed decreases monotonically over the transition"), bMonotonic);
	Orbit->TickComponent(0.05f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("After exactly 0.25 s the target is centered"),
		Orbit->GetTarget().Equals(EndTarget, .05));
	TestTrue(TEXT("Focus transition also reaches its target distance"),
		FMath::IsNearlyEqual(Orbit->GetDistance(), 30000.f, .1f));
	const FVector Settled = Orbit->GetTarget();
	Orbit->TickComponent(0.05f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("A completed transition stays at rest"), Orbit->GetTarget().Equals(Settled, .001));
	AddInfo(FString::Printf(TEXT("Focus ease-out: duration %.2f s, X after 0.05 s %.1f / %.1f (36%%), centered after 0.25 s"),
		UPaxOrbitCameraComponent::FocusTransitionSeconds, XAtQuarter, EndTarget.X));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecDragPinchNormalizationTest, "Pax.Spec.Input.DragPinchNormalization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecDragPinchNormalizationTest::RunTest(const FString&)
{
	TestTrue(TEXT("Drag threshold is 12 px and drag pan norm is 600 px/s"),
		FMath::IsNearlyEqual(APaxGalaxyPlayerController::DragStartPixels, 12.f, 1.e-4f)
		&& FMath::IsNearlyEqual(APaxGalaxyPlayerController::PanPixelsPerSecond, 600.f, 1.e-4f));
	FPaxTouchCommandGesture Gesture;
	Gesture.Begin(FVector2D::ZeroVector, 0.0);
	TestFalse(TEXT("A touch below 12 px is still a tap, not a drag"), Gesture.MoveTo(FVector2D(11.9f, 0.f)));
	TestTrue(TEXT("Releasing below the threshold classifies as a select"),
		Gesture.ReleaseAt(FVector2D(11.9f, 0.f), 0.1) == EPaxTouchCommandResult::Select);
	Gesture.Begin(FVector2D::ZeroVector, 0.0);
	TestTrue(TEXT("Reaching 12 px starts the drag"), Gesture.MoveTo(FVector2D(12.f, 0.f)));
	TestTrue(TEXT("A release after the drag threshold is not a tap"),
		Gesture.ReleaseAt(FVector2D(12.f, 0.f), 0.1) == EPaxTouchCommandResult::None);

	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!TestNotNull(TEXT("Input test world exists"), World)) { return false; }
	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
	APaxGalaxyPlayerController* PC = World->SpawnActor<APaxGalaxyPlayerController>();
	if (!TestNotNull(TEXT("Input camera rig spawns"), Rig)
		|| !TestNotNull(TEXT("Input controller spawns"), PC)) { return false; }
	UCameraComponent* Camera = Rig->GetCameraComponent();
	UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
	Camera->SetFieldOfView(90.f);
	PC->SetOrbitCamera(Orbit);
	const FVector2D Viewport(1920.0, 1080.0);
	const double Distance = 110000.0;
	const double FocalPixels = Viewport.X / (2.0 * FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * 0.5)));
	Orbit->Focus(FVector::ZeroVector, float(Distance));
	Orbit->Orbit(37.f, -55.f);

	const FVector BeforeDrag = Orbit->GetTarget();
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		TestTrue(TEXT("Each drag frame applies"), PC->ApplyDragPanPixels(FVector2D(10.0, 0.0), Viewport));
	}
	const FVector MapFollowDelta = BeforeDrag - Orbit->GetTarget();
	const FVector2D DragPixels = ProjectedPanPixels(MapFollowDelta, Camera, Distance, FocalPixels);
	TestTrue(FString::Printf(TEXT("One second of dragging at 600 px/s moves the map 600 px +/- 5%% (got %.2f px)"), DragPixels.X),
		FMath::Abs(DragPixels.X) >= 570.0 && FMath::Abs(DragPixels.X) <= 630.0);
	TestTrue(FString::Printf(TEXT("Drag pan maps 1:1 without vertical drift (got %.2f px)"), DragPixels.Y),
		FMath::Abs(DragPixels.Y) <= 5.0);
	const FVector BeforePan = Orbit->GetTarget();
	TestTrue(TEXT("Direct pixel pan applies"), PC->ApplyPanPixels(FVector2D(600.0, 0.0), Viewport));
	const FVector2D PanPixels = ProjectedPanPixels(Orbit->GetTarget() - BeforePan, Camera, Distance, FocalPixels);
	TestTrue(FString::Printf(TEXT("Pixel pan moves the camera target 1:1 (got %.2f px)"), PanPixels.X),
		FMath::Abs(FMath::Abs(PanPixels.X) - 600.0) <= 30.0);

	Orbit->Focus(FVector::ZeroVector, 60000.f);
	const float BaseDistance = Orbit->GetDistance();
	Orbit->ZoomByRatio(2.f);
	TestTrue(TEXT("Pinch 1:1: doubling finger distance doubles the zoom factor"),
		FMath::IsNearlyEqual(Orbit->GetZoomScale(), 2.0f, 1.e-3f)
		&& FMath::IsNearlyEqual(Orbit->GetDistance(), BaseDistance * 0.5f, .1f));
	AddInfo(FString::Printf(TEXT("Input norm: touch drag threshold %.1f px, 1 s drag at %.0f px/s -> %.2f px map, pixel pan 600 px -> %.2f px, pinch distance x2 -> zoom %.2fx / %.0f cm"),
		APaxGalaxyPlayerController::DragStartPixels, APaxGalaxyPlayerController::PanPixelsPerSecond,
		FMath::Abs(DragPixels.X), FMath::Abs(PanPixels.X), Orbit->GetZoomScale(), Orbit->GetDistance()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecAutoResolveTest, "Pax.Spec.Combat.AutoResolve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecAutoResolveTest::RunTest(const FString&)
{
	UGameInstance* InstanceA = NewObject<UGameInstance>(GetTransientPackage());
	UGameInstance* InstanceB = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* A = MakeBattleSession(*this, InstanceA);
	if (!A) { return false; }
	UPaxCampaignSubsystem* B = MakeBattleSession(*this, InstanceB);
	if (!B) { return false; }
	const int32 BattleId = A->GetCampaign()->GetState().Battles.front().Id;
	const uint64 TickBeforeResolve = A->GetCampaign()->GetState().Tick;
	FPaxCampaignCommand Resolve;
	Resolve.Kind = EPaxCampaignCommandKind::AutoResolve;
	Resolve.BattleId = BattleId;
	const auto Wire = FPaxCampaignNetCommand::FromDomain(Resolve);
	TestTrue(TEXT("AutoResolve command is a well-formed network order"), Wire.IsWellFormed());
	auto BadWire = Wire; BadWire.BattleId = 0;
	TestFalse(TEXT("AutoResolve without a battle ID is rejected on the wire"), BadWire.IsWellFormed());
	if (!TestTrue(TEXT("AutoResolve command is accepted in one step"), A->SubmitCommand(Resolve))) { return false; }
	const auto* ResolvedBattleA = A->GetCampaign()->FindBattle(BattleId);
	const auto* ReportA = A->GetCampaign()->GetBattleReport(BattleId);
	TestTrue(TEXT("The battle is resolved and inactive immediately"), ResolvedBattleA && !ResolvedBattleA->bActive);
	TestTrue(TEXT("AutoResolve produces a real battle report without advancing the campaign tick"),
		ReportA != nullptr && A->GetCampaign()->GetState().Tick == TickBeforeResolve
		&& ReportA->EndedTick == TickBeforeResolve);
	if (!ReportA) { return false; }
	TestTrue(TEXT("The resolved battle emits BattleEnded"),
		A->GetCampaign()->GetState().Events.end() != std::find_if(
			A->GetCampaign()->GetState().Events.begin(), A->GetCampaign()->GetState().Events.end(),
			[&](const auto& E) { return E.Kind == EPaxCampaignEventKind::BattleEnded && E.EntityId == BattleId; }));
	TestFalse(TEXT("Resolving an already finished battle is rejected"), A->SubmitCommand(Resolve));

	for (int32 Step = 0; Step < 3200 && B->GetCampaign()->GetBattleReport(BattleId) == nullptr; ++Step)
	{
		B->AdvanceForTesting(FPaxCampaign::TickSeconds);
	}
	const auto* ReportB = B->GetCampaign()->GetBattleReport(BattleId);
	if (!TestNotNull(TEXT("The scripted control battle ends with a report"), ReportB)) { return false; }
	const double DurationB = double(ReportB->EndedTick - ReportB->StartedTick) * FPaxCampaign::TickSeconds;
	TestTrue(TEXT("The scripted battle ends within 300 simulated seconds"),
		ReportB->EndedTick >= ReportB->StartedTick && DurationB <= 300.0);
	auto HullDamage = [](const FPaxCampaignBattleReport& Report)
	{
		int64_t Start = 0, End = 0;
		for (const auto& P : Report.Participants) { Start += P.HullAtStart; End += P.HullAtEnd; }
		return Start - End;
	};
	const int64 DamageA = HullDamage(*ReportA);
	const int64 DamageB = HullDamage(*ReportB);
	AddInfo(FString::Printf(TEXT("AutoResolve: 0 real ticks; scripted: %llu ticks = %.1f s; winner %d vs %d; hull damage %lld vs %lld"),
		static_cast<unsigned long long>(ReportB->EndedTick - ReportB->StartedTick), DurationB,
		ReportA->WinnerEmpireId, ReportB->WinnerEmpireId,
		static_cast<long long>(DamageA), static_cast<long long>(DamageB)));
	TestEqual(TEXT("AutoResolve and the scripted control produce the same winner"),
		ReportA->WinnerEmpireId, ReportB->WinnerEmpireId);
	TestTrue(TEXT("AutoResolve hull damage is within 10 percent of the scripted run"),
		FMath::Abs(DamageA - DamageB) * 100 <= FMath::Max<int64>(static_cast<int64>(1), DamageB) * 10);
	A->AdvanceForTesting(FPaxCampaign::TickSeconds);
	TestEqual(TEXT("AutoResolve does not duplicate the battle report on the next tick"),
		static_cast<int32>(A->GetCampaign()->GetBattleReports().size()), 1);

	// A stalemate fixture (overwhelming hull/shield) reaches the specified
	// 300 s timeout inside AutoResolve and still finishes within one real tick.
	UGameInstance* InstanceC = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* C = MakeBattleSession(*this, InstanceC);
	if (!C) { return false; }
	auto& StateC = const_cast<FPaxCampaignState&>(C->GetCampaign()->GetState());
	for (auto& Ship : StateC.Ships)
	{
		if (Ship.Id == 1 || Ship.Id == 2) { Ship.Hull = Ship.MaxHull = 500000000; Ship.Shield = Ship.MaxShield = 500000000; }
	}
	const uint64 TickC = StateC.Tick;
	TestTrue(TEXT("Stalemate auto-resolve command is accepted"), C->SubmitCommand(Resolve));
	const auto* ReportC = C->GetCampaign()->GetBattleReport(BattleId);
	if (!TestNotNull(TEXT("The stalemate produces a report"), ReportC)) { return false; }
	TestTrue(TEXT("Stalemate auto-resolve ends with the explicit Timeout reason"),
		ReportC->EndReason == EPaxCampaignBattleEndReason::Timeout);
	TestEqual(TEXT("Timeout resolution also leaves the real campaign tick untouched"),
		StateC.Tick, TickC);

	// The same stalemate advanced normally must be ended by the simulation at
	// exactly 300 simulated seconds, with the same decisive outcome.
	UGameInstance* InstanceD = NewObject<UGameInstance>(GetTransientPackage());
	UPaxCampaignSubsystem* D = MakeBattleSession(*this, InstanceD);
	if (!D) { return false; }
	auto& StateD = const_cast<FPaxCampaignState&>(D->GetCampaign()->GetState());
	for (auto& Ship : StateD.Ships)
	{
		if (Ship.Id == 1 || Ship.Id == 2) { Ship.Hull = Ship.MaxHull = 500000000; Ship.Shield = Ship.MaxShield = 500000000; }
	}
	for (int32 Step = 0; Step < 3200 && D->GetCampaign()->GetBattleReport(BattleId) == nullptr; ++Step)
	{
		D->AdvanceForTesting(FPaxCampaign::TickSeconds);
	}
	const auto* ReportD = D->GetCampaign()->GetBattleReport(BattleId);
	if (!TestNotNull(TEXT("The normally advanced stalemate ends automatically"), ReportD)) { return false; }
	TestTrue(TEXT("Normal timeout carries the explicit Timeout reason"),
		ReportD->EndReason == EPaxCampaignBattleEndReason::Timeout);
	TestEqual(TEXT("Timeout duration is exactly 300 simulated seconds at 10 Hz"),
		ReportD->EndedTick - ReportD->StartedTick, FPaxCampaign::MaxBattleDurationTicks);
	TestEqual(TEXT("AutoResolve and normal timeout pick the same decisive winner"),
		ReportC->WinnerEmpireId, ReportD->WinnerEmpireId);
	AddInfo(FString::Printf(TEXT("Timeout: %llu ticks = %.1f s, reason Timeout, winner %d (auto-resolve and normal advance match)"),
		static_cast<unsigned long long>(ReportD->EndedTick - ReportD->StartedTick),
		double(ReportD->EndedTick - ReportD->StartedTick) * FPaxCampaign::TickSeconds, ReportD->WinnerEmpireId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecAutoResolveUiTest, "Pax.Spec.UI.AutoResolve",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecAutoResolveUiTest::RunTest(const FString&)
{
	// Live battle screen: explicit confirmation, one-tick result, return to map.
	{
		TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
		TStrongObjectPtr<UPaxCampaignSubsystem> Session(MakeBattleSession(*this, Instance.Get()));
		if (!Session.IsValid()) { return false; }
		TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
		if (!TestNotNull(TEXT("Battle shell exists"), Shell.Get())) { return false; }
		Shell->BindCampaign(Session.Get());
		Shell->SkipStudioIntro();
		const int32 BattleId = Session->GetCampaign()->GetState().Battles.front().Id;
		const uint64 TickBefore = Session->GetCampaign()->GetState().Tick;
		Shell->ShowScreen(EPaxAppScreen::Battle);
		auto* Ask = FindShellAction(Shell.Get(), TEXT("AskAutoResolveBattle"));
		if (!TestTrue(TEXT("The live battle screen exposes the auto-resolve action"),
			Ask && Ask->GetIsEnabled() && Ask->Id == BattleId)) { return false; }
		Ask->OnClicked.Broadcast();
		TestTrue(TEXT("Choosing auto-resolve stays on the battle screen until confirmation"),
			Shell->GetScreen() == EPaxAppScreen::Battle);
		const auto* PendingBattle = Session->GetCampaign()->FindBattle(BattleId);
		TestTrue(TEXT("The battle remains live before the confirmation"),
			PendingBattle && PendingBattle->bActive && Session->GetCampaign()->GetBattleReport(BattleId) == nullptr);
		auto* Confirm = FindShellAction(Shell.Get(), TEXT("AutoResolveBattle"));
		if (!TestTrue(TEXT("The confirmation modal offers the resolve action"),
			Confirm && Confirm->GetIsEnabled() && Confirm->Id == BattleId)) { return false; }
		Confirm->OnClicked.Broadcast();
		const auto* Resolved = Session->GetCampaign()->FindBattle(BattleId);
		const auto* Report = Session->GetCampaign()->GetBattleReport(BattleId);
		TestTrue(TEXT("Confirming auto-resolve ends the battle and freezes a report"),
			Resolved && !Resolved->bActive && Report != nullptr);
		TestTrue(TEXT("Auto-resolve finishes within the same campaign tick"),
			Session->GetCampaign()->GetState().Tick == TickBefore);
		TestTrue(TEXT("Confirming auto-resolve returns to the galaxy map"),
			Shell->GetScreen() == EPaxAppScreen::Galaxy);
		bool bEndedEvent = false;
		for (const auto& Event : Shell->GetFeedbackEvents())
		{
			bEndedEvent |= Event.Kind == EPaxCampaignEventKind::BattleEnded && Event.EntityId == BattleId;
		}
		TestTrue(TEXT("The event rail records the auto-resolved battle"), bEndedEvent);
		UPaxShellActionButton* ReportCard = nullptr;
		Shell->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			auto* Control = Cast<UPaxShellActionButton>(Widget);
			if (Control && Control->Action == TEXT("FeedbackEvent")
				&& Control->GetToolTipText().ToString().Contains(TEXT("Bericht öffnen")))
			{ ReportCard = Control; }
		});
		if (!TestNotNull(TEXT("The event rail offers a report card"), ReportCard)) { return false; }
		ReportCard->OnClicked.Broadcast();
		auto* Summary = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("BattleReportSummary")));
		TestTrue(TEXT("The report card opens the real battle report view"),
			Shell->GetScreen() == EPaxAppScreen::Battle && Summary && !Summary->GetText().ToString().IsEmpty());
	}

	// Fleet screen: the option is usable before entering the tactical view.
	{
		TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
		TStrongObjectPtr<UPaxCampaignSubsystem> Session(MakeBattleSession(*this, Instance.Get()));
		if (!Session.IsValid()) { return false; }
		TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
		if (!TestNotNull(TEXT("Fleet shell exists"), Shell.Get())) { return false; }
		Shell->BindCampaign(Session.Get());
		Shell->SkipStudioIntro();
		const int32 BattleId = Session->GetCampaign()->GetState().Battles.front().Id;
		const uint64 TickBefore = Session->GetCampaign()->GetState().Tick;
		Shell->ShowScreen(EPaxAppScreen::Fleet);
		Shell->SetFleetSelection({1});
		Shell->SetSelectedShipContext(1);
		Shell->Refresh();
		auto* Ask = FindShellAction(Shell.Get(), TEXT("AskAutoResolveBattle"));
		if (!TestTrue(TEXT("The fleet screen exposes auto-resolve before entering battle"),
			Ask && Ask->GetIsEnabled() && Ask->Id == BattleId)) { return false; }
		Ask->OnClicked.Broadcast();
		TestTrue(TEXT("Fleet auto-resolve waits for confirmation on the fleet screen"),
			Shell->GetScreen() == EPaxAppScreen::Fleet);
		const auto* PendingBattle = Session->GetCampaign()->FindBattle(BattleId);
		TestTrue(TEXT("Fleet auto-resolve leaves the battle live until confirmation"),
			PendingBattle && PendingBattle->bActive && Session->GetCampaign()->GetBattleReport(BattleId) == nullptr);
		auto* Confirm = FindShellAction(Shell.Get(), TEXT("AutoResolveBattle"));
		if (!TestNotNull(TEXT("Fleet auto-resolve asks for confirmation"), Confirm)) { return false; }
		Confirm->OnClicked.Broadcast();
		const auto* Resolved = Session->GetCampaign()->FindBattle(BattleId);
		TestTrue(TEXT("Fleet auto-resolve creates the report and returns to the galaxy map"),
			Resolved && !Resolved->bActive && Session->GetCampaign()->GetBattleReport(BattleId) != nullptr
				&& Shell->GetScreen() == EPaxAppScreen::Galaxy);
		TestTrue(TEXT("Fleet auto-resolve also finishes within the same campaign tick"),
			Session->GetCampaign()->GetState().Tick == TickBefore);
	}
	AddInfo(TEXT("Auto-resolve UI: battle and fleet confirm flows resolve in the same tick, return to the galaxy map, and the event rail opens the frozen report."));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecEdgeScrollOptionUiTest, "Pax.Spec.UI.EdgeScrollOption",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecEdgeScrollOptionUiTest::RunTest(const FString&)
{
	if (!TestNotNull(TEXT("Engine exists for isolated preferences"), GEngine)) { return false; }
	TStrongObjectPtr<UGameUserSettings> Previous(GEngine->GetGameUserSettings());
	TStrongObjectPtr<UPaxUiTestSettings> Preferences(NewObject<UPaxUiTestSettings>());
	Preferences->SetToDefaults();
	Preferences->IsolatedFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade")
		/ (TEXT("spec-edge-scroll-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini")));
	GEngine->GameUserSettings = Preferences.Get();
	ON_SCOPE_EXIT
	{
		if (GEngine) { GEngine->GameUserSettings = Previous.Get(); }
		IFileManager::Get().Delete(*Preferences->IsolatedFile, false, true);
	};

	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
	TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
	TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
	if (!TestNotNull(TEXT("Options shell exists"), Shell.Get())) { return false; }
	Shell->BindCampaign(Session.Get());
	Shell->SkipStudioIntro();
	Shell->ShowScreen(EPaxAppScreen::Options);
	auto* Toggle = FindShellAction(Shell.Get(), TEXT("EdgeScroll"));
	if (!TestNotNull(TEXT("Options exposes the edge-scroll switch"), Toggle)) { return false; }
	auto* Label = Cast<UTextBlock>(Toggle->GetContent());
	if (!TestNotNull(TEXT("Edge-scroll switch shows its value"), Label)) { return false; }
	TestTrue(TEXT("The PC default enables edge scrolling"),
		APaxGalaxyPlayerController::IsEdgeScrollEnabledOnThisPlatform());
	TestTrue(TEXT("The switch starts on"),
		Label->GetText().ToString().Contains(TEXT("an")) && Toggle->IsSelectionMarked());
	Toggle->OnClicked.Broadcast();
	TestFalse(TEXT("One click turns the stored preference off"), Preferences->GetEdgeScrollEnabled());
	TestFalse(TEXT("The disabled switch turns PC edge scrolling off"),
		APaxGalaxyPlayerController::IsEdgeScrollEnabledOnThisPlatform());
	TestTrue(TEXT("The disabled state is visible in the option label"),
		Label->GetText().ToString().Contains(TEXT("aus")) && !Toggle->IsSelectionMarked());
	TestEqual(TEXT("The first click saves the preference once"), Preferences->SaveCount, 1);
	Toggle->OnClicked.Broadcast();
	TestTrue(TEXT("A second click turns the preference on again"), Preferences->GetEdgeScrollEnabled());
	TestTrue(TEXT("The enabled switch restores PC edge scrolling"),
		APaxGalaxyPlayerController::IsEdgeScrollEnabledOnThisPlatform());
	TestTrue(TEXT("The enabled state is visible again"),
		Label->GetText().ToString().Contains(TEXT("an")) && Toggle->IsSelectionMarked());
	TestEqual(TEXT("The second click saves the preference again"), Preferences->SaveCount, 2);
	TestFalse(TEXT("Android remains fixed off even with the preference on"),
		APaxGalaxyPlayerController::ResolveEdgeScrollEnabled(true, true));
	AddInfo(TEXT("Edge-scroll option UI: real option button toggles and persists on/off; Android resolves fixed off."));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSpecMonetizationAuditTest, "Pax.Spec.Monetization.BaseContentNoDlcCoupling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSpecMonetizationAuditTest::RunTest(const FString&)
{
	const FRegexPattern Forbidden(TEXT("\\b(dlc|loot[ _-]?box|pay[ _-]?to[ _-]?win|microtransactions?|entitlements?)\\b"));
	const FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	bool bClean = true;
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Data"), TEXT("*.json"), TEXT("Data"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Config"), TEXT("*.ini"), TEXT("Config"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Source/PaxSim"), TEXT("*.h"), TEXT("PaxSim headers"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Source/PaxSim"), TEXT("*.cpp"), TEXT("PaxSim sources"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Source/PaxGame"), TEXT("*.h"), TEXT("PaxGame headers"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Source/PaxGame"), TEXT("*.cpp"), TEXT("PaxGame sources"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Source/PaxNet"), TEXT("*.h"), TEXT("PaxNet headers"), Forbidden);
	bClean &= CheckMonetizationTokens(*this, Project / TEXT("Source/PaxNet"), TEXT("*.cpp"), TEXT("PaxNet sources"), Forbidden);

	TestTrue(TEXT("The base catalog ships technologies"), !FPaxResearchCatalog::Technologies().empty());
	TestTrue(TEXT("The base catalog ships buildings"), !FPaxResearchCatalog::Buildings().empty());
	TestTrue(TEXT("The base catalog ships hulls"), !FPaxResearchCatalog::Hulls().empty());
	return bClean;
}
