#include "PaxGalaxyGameMode.h"

#include "Engine/World.h"
#include "UObject/Package.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/CameraComponent.h"
#include "Logging/LogMacros.h"

#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxSession.h"
#include "PaxHudWidget.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxInfoPanels.h"
#include "PaxBattleSequence.h"
#include "PaxBattleTacticsPanel.h"
#include "PaxLookDev.h"
#include "PaxDemoRoundActor.h"
#include "PaxRenderPipeline.h"
#include "PaxSceneLighting.h"
#include "PaxCampaignFlow.h"
#include "PaxCampaignSubsystem.h"
#include "PaxLanRequestedMode.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameSession.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING
namespace
{
	APaxLookDevActor* GLookDevActor = nullptr;

	/** Task 2 (M7): LookDev-Buehne im laufenden Spiel umschalten (0=aus, 1=Karte, 2=Gefecht, 3=Detail). */
	void PaxLookDevHandler(const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr)
		{
			return;
		}
		if (GLookDevActor != nullptr)
		{
			GLookDevActor->Destroy();
			GLookDevActor = nullptr;
		}
		const int32 Mode = (Args.Num() > 0) ? FCString::Atoi(*Args[0]) : 0;
		if (Mode > 0)
		{
			GLookDevActor = APaxLookDevActor::BuildStage(World, Mode);
			UE_LOG(LogTemp, Log, TEXT("Pax.LookDev: Buehne in Modus %d aufgebaut"), Mode);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GLookDevCommand(
		TEXT("Pax.LookDev"),
		TEXT("LookDev-Buehne: 0=aus, 1=Karte, 2=Gefecht, 3=Detail"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PaxLookDevHandler));
}
#endif

#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"

APaxGalaxyGameMode::APaxGalaxyGameMode()
{
	// Eigener Controller (Legacy-Eingabe aus Task 5), kein Pawn: die Kamera
	// kommt aus dem Orbit-Rig, der Spieler steuert nur die Karte.
	PlayerControllerClass = APaxGalaxyPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
}

FActorSpawnParameters APaxGalaxyGameMode::MakeSpawnParameters()
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return Params;
}

APaxGalaxyMapActor* APaxGalaxyGameMode::SpawnGalaxy(UWorld* World, int32 Seed, int32 SystemCount,
	APaxGalaxyCameraRig*& OutRig, UPaxSelectionComponent*& OutSelection,
	float StartDistance, float StartPitch)
{
	OutRig = nullptr;
	OutSelection = nullptr;

	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyGameMode: SpawnGalaxy ohne World"));
		return nullptr;
	}

	const FActorSpawnParameters Params = MakeSpawnParameters();

	APaxGalaxyMapActor* Map = nullptr;
	if (TActorIterator<APaxGalaxyMapActor> It(World); It) { Map = *It; }
	if (Map == nullptr)
	{
		Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	if (Map == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyGameMode: Galaxie-Map konnte nicht gespawnt werden"));
		return nullptr;
	}

	const FString SeedTagPrefix(TEXT("PaxScene.Seed."));
	const FName SeedTag(*FString::Printf(TEXT("PaxScene.Seed.%d"), Seed));
	if (!Map->Tags.Contains(SeedTag) || Map->GetStarsComponent()->GetInstanceCount() != SystemCount)
	{
		Map->BuildGalaxy(Seed, SystemCount);
		Map->BuildRoutes();
		Map->Tags.RemoveAll([&SeedTagPrefix](const FName& Tag) { return Tag.ToString().StartsWith(SeedTagPrefix); });
		Map->Tags.Add(SeedTag);
	}

	APaxGalaxyCameraRig* Rig = nullptr;
	if (TActorIterator<APaxGalaxyCameraRig> It(World); It) { Rig = *It; }
	const bool bNewRig = (Rig == nullptr);
	if (bNewRig)
	{
		Rig = World->SpawnActor<APaxGalaxyCameraRig>(APaxGalaxyCameraRig::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	if (Rig == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyGameMode: Kamera-Rig konnte nicht gespawnt werden"));
	}

	UPaxSelectionComponent* Selection = Map->FindComponentByClass<UPaxSelectionComponent>();
	if (Selection == nullptr)
	{
		Selection = NewObject<UPaxSelectionComponent>(Map);
		Selection->RegisterComponent();
	}
	Selection->Initialize(Map);

	// Verdrahtung: Karte steuert Detailstufe ueber Kamera + Auswahl.
	Map->SetOrbitCamera(Rig != nullptr ? Rig->GetOrbitComponent() : nullptr);
	Map->SetSelection(Selection);

	// Kamerapose sofort anwenden: BeginPlay des Rigs ist noch nicht gelaufen.
	if (bNewRig && Rig != nullptr && Rig->GetOrbitComponent() != nullptr)
	{
		UPaxOrbitCameraComponent* Orbit = Rig->GetOrbitComponent();
		Orbit->Zoom(FMath::Loge(StartDistance / Orbit->GetDistance()) / FMath::Loge(0.9f));
		Orbit->Orbit(0.0f, StartPitch - Orbit->GetPitch());
		Orbit->Apply();
	}

	OutRig = Rig;
	OutSelection = Selection;

	SpawnLighting(World);

	// Task 1 (M7): Post-Process-Pipeline (Bloom, manuelle Belichtung, Vignette, Volumetrics).
	APaxRenderPipelineActor::SpawnFor(World);

	UE_LOG(LogTemp, Log, TEXT("PaxGalaxyGameMode: Galaxie mit %d Systemen (Seed %d) aufgebaut"),
		SystemCount, Seed);
	return Map;
}

void APaxGalaxyGameMode::SpawnLighting(UWorld* World)
{
	PaxSceneLighting::EnsureForWorld(World);
}

void APaxGalaxyGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (PaxCampaignFlow::IsEnabled(GetWorld()))
	{
		SpawnLighting(GetWorld());
		APaxRenderPipelineActor::SpawnFor(GetWorld());
		return; // Local campaign controllers own the shell; title is not a new game.
	}
	if (GalaxyMap == nullptr)
	{
		APaxGalaxyCameraRig* RawRig = nullptr;
		UPaxSelectionComponent* RawSelection = nullptr;
		GalaxyMap = SpawnGalaxy(GetWorld(), GalaxySeed, GalaxySystemCount, RawRig, RawSelection, StartDistance, StartPitch);
		GalaxyRig = RawRig;
	}

	Session = EnsureSession();
	if (Session == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyGameMode: keine Session - HUD entfaellt"));
		return;
	}

	APlayerController* PC = GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyGameMode: kein PlayerController - HUD entfaellt"));
		return;
	}
	if (IsValid(Hud))
	{
		RefreshHud();
		return;
	}
	// Real game players own the HUD. Headless editor fixtures have no LocalPlayer.
	if (PC->GetLocalPlayer() == nullptr) { return; }

	Hud = CreateWidget<UPaxHudWidget>(PC, UPaxHudWidget::StaticClass());
	if (Hud != nullptr)
	{
		Hud->BindSession(Session);
		Hud->AddToViewport(10);

		// Info-Panels (Task 5-7/M4) erzeugen, an Viewport haengen und ans HUD binden.
		SystemPanel = CreateWidget<UPaxSystemPanel>(PC, UPaxSystemPanel::StaticClass());
		ResearchPanel = CreateWidget<UPaxResearchPanel>(PC, UPaxResearchPanel::StaticClass());
		DesignerPanel = CreateWidget<UPaxDesignerPanel>(PC, UPaxDesignerPanel::StaticClass());
		DiplomacyPanel = CreateWidget<UPaxDiplomacyPanel>(PC, UPaxDiplomacyPanel::StaticClass());

		if (SystemPanel != nullptr)
		{
			SystemPanel->Bind(Session, GalaxyMap);
			SystemPanel->EnsureBuilt();
			SystemPanel->AddToViewport(11);
		}
		if (ResearchPanel != nullptr)
		{
			ResearchPanel->Bind(Session);
			ResearchPanel->EnsureBuilt();
			ResearchPanel->AddToViewport(11);
		}
		if (DesignerPanel != nullptr)
		{
			DesignerPanel->Bind(Session);
			DesignerPanel->EnsureBuilt();
			DesignerPanel->AddToViewport(11);
		}
		if (DiplomacyPanel != nullptr)
		{
			DiplomacyPanel->Bind(Session);
			DiplomacyPanel->EnsureBuilt();
			DiplomacyPanel->AddToViewport(11);
		}

		// Taktik-Panel (M5): Kartenwahl + Gefechtsstart.
		TacticsPanel = CreateWidget<UPaxBattleTacticsPanel>(PC, UPaxBattleTacticsPanel::StaticClass());
		if (TacticsPanel != nullptr)
		{
			TacticsPanel->Bind(Session);
			TacticsPanel->EnsureBuilt();
			TacticsPanel->AddToViewport(12);
		}

		Hud->SetPanels(SystemPanel, ResearchPanel, DesignerPanel, DiplomacyPanel);
		if (GalaxyMap != nullptr)
		{
			if (UPaxSelectionComponent* MapSelection = GalaxyMap->FindComponentByClass<UPaxSelectionComponent>())
			{
				MapSelection->OnSystemSelected.AddUObject(Hud.Get(), &UPaxHudWidget::ShowSystemPanel);
			}
		}
		Hud->Refresh();
	}

	// UI controls consume their events; unhandled input still navigates the map.
	PC->bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(InputMode);

	UE_LOG(LogTemp, Log, TEXT("PaxGalaxyGameMode: HUD gebunden (Zyklus %d)"), Session->GetCycle());
}

UPaxSessionSubsystem* APaxGalaxyGameMode::GetSession() const
{
	return Session;
}

UPaxSessionSubsystem* APaxGalaxyGameMode::EnsureSession()
{
	if (Session == nullptr)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			Session = GameInstance->GetSubsystem<UPaxSessionSubsystem>();
		}
	}

	if (Session == nullptr)
	{
		// Fallback ohne GameInstance (Automation/Headless): eigenes Subsystem.
		// UPaxSessionSubsystem ist "Within=GameInstance", also braucht es einen
		// GameInstance-Outer – hier ein transienter.
		UGameInstance* FallbackGameInstance = NewObject<UGameInstance>(GetTransientPackage());
		Session = NewObject<UPaxSessionSubsystem>(FallbackGameInstance);
		UE_LOG(LogTemp, Log, TEXT("PaxGalaxyGameMode: Session als Fallback-Subsystem erzeugt"));
	}

	if (Session->GetState().Factions.size() < 2u)
	{
		Session->StartNewGame(GalaxySeed, 0);
	}

	return Session;
}

void APaxGalaxyGameMode::RefreshHud()
{
	if (Hud != nullptr)
	{
		Hud->Refresh();
	}
}

void APaxGalaxyGameMode::EndCycle()
{
	if (Session == nullptr)
	{
		return;
	}

	Session->EndCycle();
	RefreshHud();
}

void APaxGalaxyGameMode::StartBattle(int32 PlayerTactic)
{
	Session = EnsureSession();
	if (Session == nullptr || GetWorld() == nullptr)
	{
		return;
	}
	APaxGalaxyCameraRig* RawRig = nullptr;
	UPaxSelectionComponent* MapSelection = nullptr;
	GalaxyMap = SpawnGalaxy(GetWorld(), GalaxySeed, GalaxySystemCount, RawRig, MapSelection, StartDistance, StartPitch);
	GalaxyRig = RawRig;

	FPaxGameState& State = Session->GetMutableState();
	if (State.Factions.size() < 2u || State.Fleets.size() < 2u)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyGameMode: Gefecht ohne zwei Flotten moeglich"));
		if (TacticsPanel != nullptr)
		{
			TacticsPanel->ShowResult(FSimCombatResult());
		}
		return;
	}

	const int32_t PlayerFaction = State.Factions[0].Id;
	const int32_t EnemyFaction = State.Factions[1].Id;
	const int32_t EnemyTactic = 2; // Schirm (Slice-Vorgabe)

	// Altbestand entfernen (idempotent).
	if (BattleSequence != nullptr)
	{
		HandleBattleFinished();
		BattleSequence->Destroy();
		BattleSequence = nullptr;
	}

	const int32 SystemId = (MapSelection != nullptr && MapSelection->GetSelectedSystemId() >= 0)
		? MapSelection->GetSelectedSystemId() : 0;
	const FSimCombatResult Result = State.ResolveBattle(SystemId, PlayerFaction, EnemyFaction, PlayerTactic, EnemyTactic);
	if (!Result.bValid || Result.Rounds.size() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyGameMode: kein Gefechtsprotokoll"));
		if (TacticsPanel != nullptr)
		{
			TacticsPanel->ShowResult(Result);
		}
		return;
	}

	// Protokoll in die Zeitachse uebersetzen.
	TArray<int32> AttackerHull;
	TArray<int32> DefenderHull;
	TArray<int32> AttackerShield;
	TArray<int32> DefenderShield;
	TArray<bool> Retreated;
	for (const FSimCombatRound& Round : Result.Rounds)
	{
		AttackerHull.Add(Round.AttackerHullAfter);
		DefenderHull.Add(Round.DefenderHullAfter);
		AttackerShield.Add(Round.AttackerShieldAfter);
		DefenderShield.Add(Round.DefenderShieldAfter);
		Retreated.Add(Round.bAttackerRetreated || Round.bDefenderRetreated);
	}

	// Sequenz ueber dem Geschehen spawnen (Karte liegt im Ursprung).
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const int32 VisualSystemId = GalaxyMap != nullptr && !GalaxyMap->GetStarSystemIds().IsEmpty()
		? (GalaxyMap->GetStarSystemIds().Contains(SystemId) ? SystemId : GalaxyMap->GetStarSystemIds()[0]) : SystemId;
	const FVector BattleLocation = (GalaxyMap != nullptr ? GalaxyMap->FindStarPositionById(VisualSystemId) : FVector::ZeroVector)
		+ FVector(0.0f, 0.0f, 2000.0f);
	// The clash signature is the actual resolution's read-out: all sixteen pairings
	// reach one of four distinguishable tactical characters.
	if (auto* Audio = UPaxGameAudioSubsystem::Get(this))
	{
		Audio->NotifyTacticClash(static_cast<EPaxCampaignTactic>(PlayerTactic),
			static_cast<EPaxCampaignTactic>(EnemyTactic));
	}
	BattleSequence = GetWorld()->SpawnActor<APaxBattleSequenceActor>(APaxBattleSequenceActor::StaticClass(),
		BattleLocation, FRotator::ZeroRotator, Params);
	if (BattleSequence != nullptr)
	{
		BattleSequence->BuildFromRounds(AttackerHull, DefenderHull, AttackerShield, DefenderShield, Retreated);
		BattleSequence->OnSequenceFinished.AddUniqueDynamic(this, &APaxGalaxyGameMode::HandleBattleFinished);
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			BattleReturnViewTarget = PC->GetViewTarget();
			if (!IsValid(BattleReturnViewTarget) || Cast<APaxBattleSequenceActor>(BattleReturnViewTarget) != nullptr)
			{
				BattleReturnViewTarget = GalaxyRig;
			}
			PC->bAutoManageActiveCameraTarget = false;
			PC->SetViewTarget(BattleSequence);
		}
		BattleSequence->Play();
		if (TacticsPanel != nullptr)
		{
			TacticsPanel->BindSequence(BattleSequence);
		}
	}

	// Ergebnis + Status anzeigen.
	if (TacticsPanel != nullptr)
	{
		TacticsPanel->ShowResult(Result);
		TacticsPanel->Refresh();
	}
	RefreshHud();

	UE_LOG(LogTemp, Log, TEXT("PaxGalaxyGameMode: Gefecht gestartet (Taktik %d, %d Runden)"),
		PlayerTactic, static_cast<int32>(Result.Rounds.size()));
}

void APaxGalaxyGameMode::HandleBattleFinished()
{
	if (GetWorld() != nullptr)
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (PC->GetViewTarget() == BattleSequence)
			{
				AActor* ReturnTarget = IsValid(BattleReturnViewTarget) ? BattleReturnViewTarget.Get() : GalaxyRig.Get();
				if (ReturnTarget != nullptr) { PC->SetViewTarget(ReturnTarget); }
			}
		}
	}
	if (IsValid(BattleSequence)) { BattleSequence->SetActorHiddenInGame(true); }
	RefreshHud();
}

void APaxGalaxyGameMode::StartPlay()
{
	if (PaxCampaignFlow::IsEnabled(GetWorld()))
	{
		Super::StartPlay();
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(It->Get())) { PC->RefreshCampaignPresentation(); }
		}
		return;
	}
	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* Selection = nullptr;
	GalaxyMap = SpawnGalaxy(GetWorld(), GalaxySeed, GalaxySystemCount, Rig, Selection, StartDistance, StartPitch);
	GalaxyRig = Rig;
	// BeginPlay builds panels against this same map, not a still-null field.
	Super::StartPlay();

	APlayerController* PC = GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyGameMode: kein PlayerController - nur Galaxie aufgebaut"));
		return;
	}

	if (APaxGalaxyPlayerController* PaxPC = Cast<APaxGalaxyPlayerController>(PC))
	{
		PaxPC->SetMapActor(GalaxyMap);
		PaxPC->SetOrbitCamera(Rig != nullptr ? Rig->GetOrbitComponent() : nullptr);
		PaxPC->SetSelection(Selection);
	}

	if (Rig != nullptr)
	{
		// View-Target setzen und Auto-Manage aus: sonst ueberschreibt
		// APlayerController::AutoManageActiveCameraTarget das Rig beim Pawn-Reset.
		PC->bAutoManageActiveCameraTarget = false;
		PC->SetViewTarget(Rig);
	}

	// Diagnose (Task 9): View-Target und Kamerapose nach dem Setzen pruefen.
	UE_LOG(LogTemp, Log, TEXT("PaxGalaxyGameMode: ViewTarget=%s AutoManage=%d CamLoc=%s"),
		*GetNameSafe(PC->GetViewTarget()), PC->bAutoManageActiveCameraTarget ? 1 : 0,
		Rig != nullptr && Rig->GetCameraComponent() != nullptr
			? *Rig->GetCameraComponent()->GetComponentLocation().ToString()
			: TEXT("kein Cam"));

	// --- Zuschauer-Demo (Pax.Demo): komplette Runde automatisch abspielen. ---
	// Nur wenn die Map /Pax/Demo/DemoRound (oder ein Demo-Flag) aktiv ist,
	// sonst bleibt das normale Spiel unveraendert.
	if (UWorld* World = GetWorld())
	{
		const FString MapName = World->GetMapName();
		if (!bDemoStarted && (MapName.Contains(TEXT("DemoRound")) || MapName.Contains(TEXT("Demo"))))
		{
			APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>(
				APaxDemoRoundActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator,
				MakeSpawnParameters());
			if (Demo != nullptr)
			{
				bDemoStarted = true;
				Demo->BuildPlanning();
				Demo->Build();
				Demo->EndPlanning();
				Demo->StartBattle();
				if (PC != nullptr && Demo->GetSequence() != nullptr)
				{
					PC->SetViewTarget(Demo->GetSequence());
				}
				UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Zuschauer-Runde gestartet (Map %s)"), *MapName);
			}
		}
	}
}

void APaxGalaxyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty()) { return; }
	if (UGameplayStatics::ParseOption(Options,PaxLanRequestedMode::Option)==PaxLanRequestedMode::Name(PaxLanRequestedMode::EMode::SectorSurvival))
	{
		ErrorMessage=TEXT("Dieser Host spielt eine Kampagne. Wähle den LAN-Beitritt im Kampagnenmenü.");
		return;
	}
	if (!PaxCampaignFlow::IsEnabled(GetWorld())) { return; }
	int32 Players = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (IsValid(It->Get())) { ++Players; }
	}
	if (Players >= 2) { ErrorMessage = TEXT("Diese LAN-Partie hat bereits zwei Spieler."); return; }
	const UPaxCampaignSubsystem* Campaign = GetGameInstance() ? GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>() : nullptr;
	if (!Campaign || !Campaign->HasActiveGame()) { ErrorMessage = TEXT("Der Host hat noch keine Kampagne gestartet."); }
}

void APaxGalaxyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (!PaxCampaignFlow::IsEnabled(GetWorld())) { return; }
	APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(NewPlayer);
	if (!PC) { return; }
	TSet<int32> Assigned;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const APaxGalaxyPlayerController* Other = Cast<APaxGalaxyPlayerController>(It->Get()); Other && Other != PC)
		{
			Assigned.Add(Other->GetCampaignEmpire());
		}
	}
	if (Assigned.Contains(0) && Assigned.Contains(1))
	{
		if (GameSession) { GameSession->KickPlayer(PC, FText::FromString(TEXT("Diese Partie ist voll."))); }
		return;
	}
	const int32 EmpireId = Assigned.Contains(0) ? 1 : 0;
	PC->SetCampaignEmpire(EmpireId);
	UPaxCampaignSubsystem* Campaign = GetGameInstance() ? GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>() : nullptr;
	if (Campaign && !PC->IsLocalController())
	{
		Campaign->SetRemoteEmpireConnected(EmpireId, true);
		PC->SendCampaignSnapshot(Campaign->BuildNetworkSnapshot());
	}
	PC->RefreshCampaignPresentation();
}

void APaxGalaxyGameMode::Logout(AController* Exiting)
{
	const APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(Exiting);
	const bool bRemoteCampaignPlayer = PaxCampaignFlow::IsEnabled(GetWorld()) && PC && !PC->IsLocalController();
	const int32 EmpireId = PC ? PC->GetCampaignEmpire() : -1;
	Super::Logout(Exiting);
	if (bRemoteCampaignPlayer && GetGameInstance())
	{
		if (UPaxCampaignSubsystem* Campaign = GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>()) { Campaign->SetRemoteEmpireConnected(EmpireId, false); }
	}
}
