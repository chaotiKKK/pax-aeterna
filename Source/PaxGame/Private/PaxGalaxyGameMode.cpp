#include "PaxGalaxyGameMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/CameraComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Logging/LogMacros.h"

#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxSession.h"
#include "PaxHudWidget.h"
#include "PaxInfoPanels.h"
#include "PaxBattleSequence.h"
#include "PaxBattleTacticsPanel.h"
#include "PaxLookDev.h"
#include "PaxDemoRoundActor.h"
#include "PaxRenderPipeline.h"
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

	APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>(APaxGalaxyMapActor::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Map == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyGameMode: Galaxie-Map konnte nicht gespawnt werden"));
		return nullptr;
	}

	Map->BuildGalaxy(Seed, SystemCount);
	Map->BuildRoutes();

	APaxGalaxyCameraRig* Rig = World->SpawnActor<APaxGalaxyCameraRig>(APaxGalaxyCameraRig::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Rig == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyGameMode: Kamera-Rig konnte nicht gespawnt werden"));
	}

	UPaxSelectionComponent* Selection = NewObject<UPaxSelectionComponent>(Map);
	if (Selection != nullptr)
	{
		Selection->RegisterComponent();
		Selection->Initialize(Map);
	}

	// Verdrahtung: Karte steuert Detailstufe ueber Kamera + Auswahl.
	Map->SetOrbitCamera(Rig != nullptr ? Rig->GetOrbitComponent() : nullptr);
	Map->SetSelection(Selection);

	// Kamerapose sofort anwenden: BeginPlay des Rigs ist noch nicht gelaufen.
	if (Rig != nullptr && Rig->GetOrbitComponent() != nullptr)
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
	if (World == nullptr)
	{
		return;
	}
	const FActorSpawnParameters Params = MakeSpawnParameters();

	// Key-Licht: schmael einfallendes Kunstlicht, damit das Default-Material der
	// Stern-Instanzen (ISM ohne Usage-Flag) nicht schwarz bleibt.
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FVector(0.0f, 0.0f, 20000.0f), FRotator(-50.0f, 35.0f, 0.0f), Params);
	if (Sun != nullptr)
	{
		if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunLight->SetIntensity(6.0f);
			SunLight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.90f));
		}
	}

	// Ambient: SkyLight verhindert, dass die Schattenseite komplett schwarz ist.
	ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Sky != nullptr)
	{
		if (USkyLightComponent* SkyLight = Sky->GetLightComponent())
		{
			SkyLight->SetIntensity(0.6f);
			SkyLight->SetLightColor(FLinearColor(0.35f, 0.45f, 0.65f));
			SkyLight->RecaptureSky();
		}
	}
}

void APaxGalaxyGameMode::BeginPlay()
{
	Super::BeginPlay();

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
		Hud->Refresh();
	}

	// Maus + Touch: Cursor zeigen, UI-only (Touch bleibt ueber den Controller).
	PC->bShowMouseCursor = true;
	FInputModeUIOnly InputMode;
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
		BattleSequence->Destroy();
		BattleSequence = nullptr;
	}

	const FSimCombatResult Result = State.ResolveBattle(0, PlayerFaction, EnemyFaction, PlayerTactic, EnemyTactic);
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
	BattleSequence = GetWorld()->SpawnActor<APaxBattleSequenceActor>(APaxBattleSequenceActor::StaticClass(),
		FVector(0.0f, 0.0f, 2000.0f), FRotator::ZeroRotator, Params);
	if (BattleSequence != nullptr)
	{
		BattleSequence->BuildFromRounds(AttackerHull, DefenderHull, AttackerShield, DefenderShield, Retreated);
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

void APaxGalaxyGameMode::StartPlay()
{
	Super::StartPlay();

	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* Selection = nullptr;
	GalaxyMap = SpawnGalaxy(GetWorld(), GalaxySeed, GalaxySystemCount, Rig, Selection);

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
		if (MapName.Contains(TEXT("DemoRound")) || MapName.Contains(TEXT("Demo")))
		{
			APaxDemoRoundActor* Demo = World->SpawnActor<APaxDemoRoundActor>(
				APaxDemoRoundActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator,
				MakeSpawnParameters());
			if (Demo != nullptr)
			{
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