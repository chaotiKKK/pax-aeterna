#include "PaxBattleTacticsPanel.h"

#include "PaxHudFactory.h"
#include "PaxSession.h"
#include "PaxGalaxyGameMode.h"
#include "PaxUiStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Logging/LogMacros.h"

#include "PaxBattleSequence.h"
#include "FPaxSimTypes.h"

TSharedRef<SWidget> UPaxBattleTacticsPanel::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TacticsRoot"));
		WidgetTree->RootWidget = Canvas;

		// Panel rechts (x 1000..1400, y 120..640), Task 5/M7: Rahmen + Typo-Skala.
		UPanelWidget* Panel = PaxHudFactory::MakeVertical(WidgetTree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, Panel, 1480.0f, 112.0f, 420.0f, 600.0f))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame,1480.f,112.f,420.f,600.f);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, 1000.0f, 120.0f, 400.0f, 520.0f);
		}
		Root = Panel;

		if (UVerticalBox* Box = Cast<UVerticalBox>(Panel))
		{
			if (UTextBlock* Title = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Taktik-Karten"), EPaxTextRole::Header, EPaxColorRole::TextPrimary))
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Title))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			BodyText = PaxHudFactory::MakeStyledText(WidgetTree,
				TEXT("Gegner: unbekannte Taktik\n\nHalten  – Fernband: Raketen x2\nDurchbruch – Nahband: Ionen x2\nSchirm  – Kapitalschiffe ab 4. Rumpf absorbieren"),
				EPaxTextRole::Body, EPaxColorRole::TextSecondary);
			if (BodyText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BodyText))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
				}
			}

			HoldButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Halten"));
			if (HoldButton != nullptr)
			{
				HoldButton->OnClicked.AddDynamic(this, &UPaxBattleTacticsPanel::HandleHold);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(HoldButton))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}

			BreakButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Durchbruch"));
			if (BreakButton != nullptr)
			{
				BreakButton->OnClicked.AddDynamic(this, &UPaxBattleTacticsPanel::HandleBreak);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BreakButton))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}

			ShieldButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Schirm"));
			if (ShieldButton != nullptr)
			{
				ShieldButton->OnClicked.AddDynamic(this, &UPaxBattleTacticsPanel::HandleShield);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(ShieldButton))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
				}
			}

			// Task 6/M7: Speed + Skip (Cinematic-Steuerung).
			if (UPanelWidget* Controls = PaxHudFactory::MakeHorizontal(WidgetTree))
			{
				if (UHorizontalBox* Row = Cast<UHorizontalBox>(Controls))
				{
					SpeedButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Tempo 1x"));
					if (SpeedButton != nullptr)
					{
						SpeedButton->OnClicked.AddDynamic(this, &UPaxBattleTacticsPanel::HandleSpeed);
						if (UHorizontalBoxSlot* HSlot = Row->AddChildToHorizontalBox(SpeedButton))
						{
							HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
							HSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
						}
					}

					SkipButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Überspringen"));
					if (SkipButton != nullptr)
					{
						SkipButton->OnClicked.AddDynamic(this, &UPaxBattleTacticsPanel::HandleSkip);
						if (UHorizontalBoxSlot* HSlot = Row->AddChildToHorizontalBox(SkipButton))
						{
							HSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
						}
					}

					if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Controls))
					{
						VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
					}
				}
			}

			ResultText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Bereit."), EPaxTextRole::Body, EPaxColorRole::Warning);
			if (ResultText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(ResultText))
				{
					VSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
				}
			}

			// Statuszeile (Zyklus/Flotten/Relation), damit das Ergebnis nicht ueberschrieben wird.
			StatusText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT(""), EPaxTextRole::Caption, EPaxColorRole::TextSecondary);
			if (StatusText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(StatusText))
				{
					VSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
				}
			}
		}
	}

	return Super::RebuildWidget();
}

void UPaxBattleTacticsPanel::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		RebuildWidget();
	}
}

void UPaxBattleTacticsPanel::Refresh()
{
	if (Session == nullptr)
	{
		return;
	}

	// Statuszeile schreiben – das Gefechtsergebnis (ResultText) bleibt erhalten.
	UTextBlock* Target = (StatusText != nullptr) ? StatusText : ResultText;
	if (Target == nullptr)
	{
		return;
	}

	const FPaxGameState& State = Session->GetState();
	const int32_t PlayerFleets = static_cast<int32_t>(State.Fleets.size());
	Target->SetText(FText::FromString(FString::Printf(
		TEXT("Zyklus %d  |  Flotten %d  |  Relation %d\nGewaehlt: %s"),
		Session->GetCycle(), PlayerFleets, State.Diplomacy.Relation,
		SelectedTactic == 0 ? TEXT("Halten") : (SelectedTactic == 1 ? TEXT("Durchbruch") : TEXT("Schirm")))));
}

void UPaxBattleTacticsPanel::HandleHold()
{
	StartBattle(0);
}

void UPaxBattleTacticsPanel::HandleBreak()
{
	StartBattle(1);
}

void UPaxBattleTacticsPanel::HandleShield()
{
	StartBattle(2);
}

void UPaxBattleTacticsPanel::HandleSpeed()
{
	// 1x -> 2x -> 4x -> 1x (Task 6/M7).
	SpeedStage = (SpeedStage >= 4) ? 1 : SpeedStage * 2;
	if (Sequence != nullptr)
	{
		Sequence->SetSpeed(static_cast<float>(SpeedStage));
	}
	if (SpeedButton != nullptr)
	{
		UTextBlock* Label = Cast<UTextBlock>(SpeedButton->GetContent());
		if (Label != nullptr)
		{
			Label->SetText(FText::FromString(FString::Printf(TEXT("Tempo %dx"), SpeedStage)));
		}
	}
}

void UPaxBattleTacticsPanel::HandleSkip()
{
	if (Sequence != nullptr)
	{
		Sequence->SkipToEnd();
	}
}

void UPaxBattleTacticsPanel::StartBattle(int32 PlayerTactic)
{
	SelectedTactic = PlayerTactic;
	if (Session == nullptr)
	{
		return;
	}

	// Im Spiel: der GameMode rechnet das Gefecht, spawnt die 3D-Sequenz und meldet
	// das Ergebnis ueber ShowResult zurueck. So gibt es nur einen Codeweg.
	if (UWorld* World = GetWorld())
	{
		if (APaxGalaxyGameMode* Mode = Cast<APaxGalaxyGameMode>(World->GetAuthGameMode()))
		{
			Mode->StartBattle(PlayerTactic);
			return;
		}
	}

	// Fallback (Tests ohne GameMode): Regeln direkt rechnen.
	FPaxGameState& State = Session->GetMutableState();
	if (State.Factions.size() < 2 || State.Fleets.size() < 2)
	{
		ShowResult(FSimCombatResult());
		return;
	}

	const int32_t PlayerFaction = State.Factions[0].Id;
	const int32_t EnemyFaction = State.Factions[1].Id;
	const int32_t EnemyTactic = 2; // Schirm (deterministisch, Slice-Vorgabe)

	ShowResult(State.ResolveBattle(0, PlayerFaction, EnemyFaction, PlayerTactic, EnemyTactic));
	Refresh();
}

void UPaxBattleTacticsPanel::ShowResult(const FSimCombatResult& InResult)
{
	LastResult = InResult;

	if (ResultText == nullptr)
	{
		return;
	}

	if (!InResult.bValid || InResult.Rounds.size() == 0)
	{
		ResultText->SetText(FText::FromString(TEXT("Gefecht nicht moeglich: zu wenige Flotten.")));
		return;
	}

	ResultText->SetText(FText::FromString(FString::Printf(
		TEXT("Gefecht: %d Runden\nEigene Huelle %d  |  Gegner %d\n%s"),
		static_cast<int32>(InResult.Rounds.size()),
		InResult.AttackerHullRemaining,
		InResult.DefenderHullRemaining,
		InResult.bAttackerWon ? TEXT("Sieg") : TEXT("Niederlage"))));
}
