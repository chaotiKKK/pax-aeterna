#include "PaxDemoRoundActor.h"

#include "Engine/GameInstance.h"
#include "UObject/Package.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Logging/LogMacros.h"

#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyGameMode.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxSession.h"
#include "PaxHudWidget.h"
#include "PaxBattleSequence.h"

namespace
{
	APaxGalaxyGameMode* FindGalaxyMode(UWorld* World)
	{
		if (World == nullptr) { return nullptr; }
		if (APaxGalaxyGameMode* Mode = World->GetAuthGameMode<APaxGalaxyGameMode>()) { return Mode; }
		if (TActorIterator<APaxGalaxyGameMode> It(World); It) { return *It; }
		return nullptr;
	}
}

APaxDemoRoundActor::APaxDemoRoundActor()
{
	PrimaryActorTick.bCanEverTick = false;
}

void APaxDemoRoundActor::BuildPlanning()
{
	if (UWorld* World = GetWorld())
	{
		APaxGalaxyGameMode* Mode = FindGalaxyMode(World);
		if (Mode != nullptr)
		{
			Session = Mode->EnsureSession();
			if (Mode->GetHud() != nullptr) { Hud = Mode->GetHud(); }
		}
		else if (Session == nullptr)
		{
			if (UGameInstance* GI = GetGameInstance()) { Session = GI->GetSubsystem<UPaxSessionSubsystem>(); }
		}

		// Fallback fuer Automation-Welten ohne Subsystem: transient erzeugen.
		// Outer muss eine GameInstance sein (ClassWithin=GameInstance), sonst
		// meckert die Engine (invalid Outer).
		if (Session == nullptr)
		{
			UGameInstance* GI = GetGameInstance();
			if (GI == nullptr)
			{
				GI = NewObject<UGameInstance>(GetTransientPackage());
			}
			Session = NewObject<UPaxSessionSubsystem>(GI);
		}
		if (Session != nullptr && Session->GetState().Factions.size() < 2u)
		{
			Session->StartNewGame(42, 0);
		}

		// Karte + Kamera + Auswahl (wie APaxGalaxyGameMode::StartPlay).
		// SpawnGalaxy erwartet rohe Pointer-Referenzen; die TObjectPtr-Felder
		// werden danach zugewiesen.
		APaxGalaxyCameraRig* RawRig = nullptr;
		UPaxSelectionComponent* RawSelection = nullptr;
		GalaxyMap = APaxGalaxyGameMode::SpawnGalaxy(World,
			Mode != nullptr ? Mode->GetGalaxySeed() : 42,
			Mode != nullptr ? Mode->GetGalaxySystemCount() : 8,
			RawRig, RawSelection, 30000.0f, -55.0f);
		Rig = RawRig;
		Selection = RawSelection;
		if (GalaxyMap != nullptr)
		{
			// Demo-Kamera auf einen Ueberblick (ruhig, ohne Orbit-Eingriff).
			if (Rig != nullptr && Rig->GetCameraComponent() != nullptr)
			{
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					PC->bAutoManageActiveCameraTarget = false;
					PC->SetViewTarget(Rig);
				}
			}
		}

		// Reuse the game HUD; a standalone demo only creates its own once.
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (APaxGalaxyPlayerController* PaxPC = Cast<APaxGalaxyPlayerController>(PC))
			{
				PaxPC->SetMapActor(GalaxyMap);
				PaxPC->SetOrbitCamera(Rig != nullptr ? Rig->GetOrbitComponent() : nullptr);
				PaxPC->SetSelection(Selection);
			}
			if (!IsValid(Hud) && PC->GetLocalPlayer() != nullptr)
			{
				Hud = CreateWidget<UPaxHudWidget>(PC, UPaxHudWidget::StaticClass());
			}
			if (Hud != nullptr)
			{
				Hud->BindSession(Session);
				Hud->EnsureBuilt();
				if (!Hud->IsInViewport()) { Hud->AddToViewport(10); }
				Hud->Refresh();
			}
		}
	}

	Phase = EPaxDemoPhase::Planning;
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Planungsphase: Karte + Session (Zyklus %d, %d Flotten)"),
		Session != nullptr ? Session->GetCycle() : 0,
		Session != nullptr ? Session->GetState().Fleets.size() : 0);
}

void APaxDemoRoundActor::Build()
{
	if (Session == nullptr)
	{
		return;
	}

	// Ein sichtbarer Bauschritt: Energieanlage (Typ 1) im System 0.
	Session->Build(0, 1);
	if (Hud != nullptr)
	{
		Hud->Refresh();
	}
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Gebaeude gebaut (%d)"),
		Session->GetState().Buildings.size());
}

void APaxDemoRoundActor::EndPlanning()
{
	Phase = EPaxDemoPhase::Ready;
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Planung beendet -> bereit fuer Gefecht"));
}

void APaxDemoRoundActor::StartBattle()
{
	if (Session == nullptr)
	{
		return;
	}
	if (APaxGalaxyGameMode* Mode = FindGalaxyMode(GetWorld()))
	{
		// The spectator uses the same battle and speed/skip controls as the player.
		Mode->StartBattle(0);
		Sequence = Mode->GetBattleSequence();
		if (Sequence == nullptr || !Sequence->IsPlaying()) { return; }
		Sequence->OnRoundPlayed.AddUniqueDynamic(this, &APaxDemoRoundActor::HandleRoundPlayed);
		Sequence->OnFleetDestroyed.AddUniqueDynamic(this, &APaxDemoRoundActor::HandleFleetDestroyed);
		Sequence->OnSequenceFinished.AddUniqueDynamic(this, &APaxDemoRoundActor::HandleSequenceFinished);
		Sequence->SetSpeed(0.25f);
		Phase = EPaxDemoPhase::Battle;
		return;
	}

	FPaxGameState& State = Session->GetMutableState();
	if (State.Factions.size() < 2u || State.Fleets.size() < 2u)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PaxDemo] kein Gefecht moeglich (zu wenige Flotten)"));
		return;
	}

	// Altbestand entfernen (idempotent).
	if (Sequence != nullptr)
	{
		Sequence->Destroy();
		Sequence = nullptr;
	}

	const int32_t PlayerFaction = State.Factions[0].Id;
	const int32_t EnemyFaction = State.Factions[1].Id;
	const int32_t EnemyTactic = 2; // Schirm

	const FSimCombatResult Result = State.ResolveBattle(0, PlayerFaction, EnemyFaction, 0, EnemyTactic);
	if (!Result.bValid || Result.Rounds.size() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PaxDemo] kein Gefechtsprotokoll"));
		return;
	}

	// Protokoll in die Zeitachse uebersetzen.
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

	// Sequenz ueber dem Geschehen spawnen.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Sequence = GetWorld()->SpawnActor<APaxBattleSequenceActor>(APaxBattleSequenceActor::StaticClass(),
		FVector(0.0f, 0.0f, 2000.0f), FRotator::ZeroRotator, Params);
	if (Sequence == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("[PaxDemo] Sequenz konnte nicht gespawnt werden"));
		return;
	}

	Sequence->BuildFromRounds(AttackerHull, DefenderHull, AttackerShield, DefenderShield, Retreated);

	// Events -> Phase Result, sobald die Sequenz endet.
	Sequence->OnRoundPlayed.AddUniqueDynamic(this, &APaxDemoRoundActor::HandleRoundPlayed);
	Sequence->OnFleetDestroyed.AddUniqueDynamic(this, &APaxDemoRoundActor::HandleFleetDestroyed);
	Sequence->OnSequenceFinished.AddUniqueDynamic(this, &APaxDemoRoundActor::HandleSequenceFinished);

	// Zuschauer-Tempo: 0,25x (die komplette Runde in Ruhe ansehen).
	Sequence->SetSpeed(0.25f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->bAutoManageActiveCameraTarget = false;
		PC->SetViewTarget(Sequence);
	}
	Phase = EPaxDemoPhase::Battle;
	Sequence->Play();
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Gefecht gestartet (%d Runden, Tempo 0,25x)"),
		static_cast<int32>(Result.Rounds.size()));
}

void APaxDemoRoundActor::EndCycle()
{
	if (Session == nullptr)
	{
		return;
	}

	Session->EndCycle();
	if (Sequence != nullptr)
	{
		Sequence->SkipToEnd();
		HandleSequenceFinished();
		Sequence->Destroy();
		Sequence = nullptr;
	}
	if (Hud != nullptr)
	{
		Hud->Refresh();
	}

	Phase = EPaxDemoPhase::Planning;
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Zyklus %d abgeschlossen (E %d, L %d, I %d, F %d)"),
		Session->GetCycle(),
		Session->GetState().Resources.Energy,
		Session->GetState().Resources.Alloys,
		Session->GetState().Resources.Influence,
		Session->GetState().Resources.ResearchPoints);
}

float APaxDemoRoundActor::GetCameraDollyAlpha() const
{
	return (Sequence != nullptr) ? Sequence->GetCameraDollyAlpha() : 0.0f;
}
void APaxDemoRoundActor::HandleRoundPlayed(int32 RoundIndex)
{
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] Runde %d gespielt"), RoundIndex);
}

void APaxDemoRoundActor::HandleFleetDestroyed(bool bDefender)
{
	UE_LOG(LogTemp, Log, TEXT("[PaxDemo] %s zerstoert -> Phase Result (Zyklus %d)"),
		bDefender ? TEXT("Verteidiger") : TEXT("Angreifer"),
		Session != nullptr ? Session->GetCycle() : 0);

	// Completion owns the phase/view transition after the final round is shown.
	if (Hud != nullptr)
	{
		Hud->Refresh();
	}
}

void APaxDemoRoundActor::HandleSequenceFinished()
{
	Phase = EPaxDemoPhase::Result;
	if (GetWorld() != nullptr)
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (PC->GetViewTarget() == Sequence && IsValid(Rig)) { PC->SetViewTarget(Rig); }
		}
	}
	if (IsValid(Sequence)) { Sequence->SetActorHiddenInGame(true); }
	if (IsValid(Hud)) { Hud->Refresh(); }
}

void APaxDemoRoundActor::SkipToEnd()
{
	if (Sequence == nullptr)
	{
		return;
	}
	Sequence->SkipToEnd();
	Phase = EPaxDemoPhase::Result;
}
