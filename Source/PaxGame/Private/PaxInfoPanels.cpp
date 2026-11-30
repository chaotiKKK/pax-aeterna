#include "PaxInfoPanels.h"

#include "PaxHudFactory.h"
#include "PaxSession.h"
#include "PaxGalaxyMapActor.h"
#include "PaxUiStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
	/** Ein Container-Panel mit Body-Text und Buttons (X/Y/W/H in Pixel). */
	UPanelWidget* BuildPanel(UWidgetTree* Tree, UTextBlock*& OutBody, float X, float Y, float W, float H)
	{
		UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		Tree->RootWidget = Canvas;

		UPanelWidget* Panel = PaxHudFactory::MakeVertical(Tree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(Tree, Panel, X, Y, W, H))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame, X, Y, W, H);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, X, Y, W, H);
		}

		if (UVerticalBox* Box = Cast<UVerticalBox>(Panel))
		{
			OutBody = PaxHudFactory::MakeStyledText(Tree, TEXT(""), EPaxTextRole::Body, EPaxColorRole::TextSecondary);
			if (OutBody != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(OutBody))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}
		}
		return Panel;
	}

	UVerticalBox* AsBox(UPanelWidget* Panel)
	{
		return (Panel != nullptr) ? Cast<UVerticalBox>(Panel) : nullptr;
	}

	void AddPanelHeading(UWidgetTree* Tree, UVerticalBox* Box, const FString& Text)
	{
		if (UTextBlock* Heading = PaxHudFactory::MakeStyledText(Tree, Text,
			EPaxTextRole::Caption, EPaxColorRole::Concordia))
		{
			if (UVerticalBoxSlot* Slot = Box->AddChildToVerticalBox(Heading))
			{
				Slot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
			}
		}
	}
}

// --- UPaxSystemPanel -------------------------------------------------------

TSharedRef<SWidget> UPaxSystemPanel::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SystemRoot"));
		WidgetTree->RootWidget = Canvas;

		UPanelWidget* Panel = PaxHudFactory::MakeVertical(WidgetTree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, Panel, 20.0f, 112.0f, 360.0f, 246.0f))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame, 20.0f, 112.0f, 360.0f, 246.0f);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, 20.0f, 112.0f, 360.0f, 246.0f);
		}
		Root = Panel;

		if (UVerticalBox* Box = AsBox(Panel))
		{
			AddPanelHeading(WidgetTree, Box, TEXT("SYSTEM / KOLONIE"));
			TitleText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Kein System"), EPaxTextRole::Header, EPaxColorRole::TextPrimary);
			if (TitleText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(TitleText))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			BodyText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT(""), EPaxTextRole::Body, EPaxColorRole::TextSecondary);
			if (BodyText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BodyText))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			BuildButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Gebaeude bauen (Energieanlage)"));
			if (BuildButton != nullptr)
			{
				BuildButton->OnClicked.AddDynamic(this, &UPaxSystemPanel::HandleBuild);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BuildButton))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}
		}
	}

	return Super::RebuildWidget();
}

void UPaxSystemPanel::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		RebuildWidget();
	}
}

void UPaxSystemPanel::ShowSystem(int32 SystemId)
{
	SelectedSystemId = SystemId;
	Refresh();
}

void UPaxSystemPanel::Refresh()
{
	if (TitleText != nullptr)
	{
		TitleText->SetText(FText::FromString(SelectedSystemId >= 0
			? FString::Printf(TEXT("System %d"), SelectedSystemId) : FString(TEXT("System auswählen"))));
	}
	if (BodyText == nullptr)
	{
		return;
	}

	FString Position = TEXT("-");
	if (Map != nullptr && SelectedSystemId >= 0)
	{
		const int32 Index = Map->GetStarSystemIds().IndexOfByKey(SelectedSystemId);
		if (Index != INDEX_NONE && Map->GetStarPositions().IsValidIndex(Index))
		{
			const FVector& Location = Map->GetStarPositions()[Index];
			Position = FString::Printf(TEXT("X %.0f / Y %.0f"), Location.X, Location.Y);
		}
	}

	const int32 BuildingCount = (Session != nullptr) ? static_cast<int32>(Session->GetState().Buildings.size()) : 0;
	BodyText->SetText(FText::FromString(FString::Printf(
		TEXT("Position %s\nGebaeude: %d\nAuswahl: %s"),
		*Position,
		BuildingCount,
		SelectedSystemId >= 0 ? TEXT("aktiv") : TEXT("keine"))));
}

void UPaxSystemPanel::HandleBuild()
{
	if (Session == nullptr || SelectedSystemId < 0)
	{
		return;
	}

	Session->Build(SelectedSystemId, 1);
	Refresh();
}

// --- UPaxResearchPanel -----------------------------------------------------

TSharedRef<SWidget> UPaxResearchPanel::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ResearchRoot"));
		WidgetTree->RootWidget = Canvas;

		UPanelWidget* Panel = PaxHudFactory::MakeVertical(WidgetTree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, Panel, 20.0f, 366.0f, 360.0f, 210.0f))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame, 20.0f, 366.0f, 360.0f, 210.0f);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, 20.0f, 366.0f, 360.0f, 210.0f);
		}
		Root = Panel;

		if (UVerticalBox* Box = AsBox(Panel))
		{
			AddPanelHeading(WidgetTree, Box, TEXT("FORSCHUNG"));
			BodyText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Flux / Aegis"), EPaxTextRole::Body, EPaxColorRole::TextPrimary);
			if (BodyText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BodyText))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			if (UButton* Flux = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Flux: Kinetik-Schule")))
			{
				Flux->OnClicked.AddDynamic(this, &UPaxResearchPanel::HandleChooseFlux);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Flux))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}

			if (UButton* Aegis = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Aegis: Schild-Schule")))
			{
				Aegis->OnClicked.AddDynamic(this, &UPaxResearchPanel::HandleChooseAegis);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Aegis))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}
		}
	}

	return Super::RebuildWidget();
}

void UPaxResearchPanel::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		RebuildWidget();
	}
}

void UPaxResearchPanel::Refresh()
{
	if (BodyText == nullptr || Session == nullptr)
	{
		return;
	}

	const FPaxGameState& State = Session->GetState();
	BodyText->SetText(FText::FromString(FString::Printf(
		TEXT("Flux  Stufe %d  Entscheidung %d\nAegis Stufe %d  Entscheidung %d\nForschungspunkte %d"),
		State.Research.PathAStage,
		State.Research.PathADecision,
		State.Research.PathBStage,
		State.Research.PathBDecision,
		State.Resources.ResearchPoints)));
}

void UPaxResearchPanel::HandleChooseFlux()
{
	if (Session == nullptr)
	{
		return;
	}
	Session->ChooseResearch(0, 1);
	Refresh();
}

void UPaxResearchPanel::HandleChooseAegis()
{
	if (Session == nullptr)
	{
		return;
	}
	Session->ChooseResearch(1, 1);
	Refresh();
}

// --- UPaxDesignerPanel -----------------------------------------------------

TSharedRef<SWidget> UPaxDesignerPanel::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DesignerRoot"));
		WidgetTree->RootWidget = Canvas;

		UPanelWidget* Panel = PaxHudFactory::MakeVertical(WidgetTree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, Panel, 20.0f, 592.0f, 360.0f, 300.0f))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame, 20.0f, 592.0f, 360.0f, 300.0f);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, 20.0f, 592.0f, 360.0f, 300.0f);
		}
		Root = Panel;

		if (UVerticalBox* Box = AsBox(Panel))
		{
			AddPanelHeading(WidgetTree, Box, TEXT("FLOTTENENTWURF"));
			BodyText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Korvette / Rumpf und Module"), EPaxTextRole::Body, EPaxColorRole::TextPrimary);
			if (BodyText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BodyText))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			if (UButton* Add = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Modul hinzufuegen (Kinetik)")))
			{
				Add->OnClicked.AddDynamic(this, &UPaxDesignerPanel::HandleAddModule);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Add))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}

			if (UButton* Save = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Design speichern")))
			{
				Save->OnClicked.AddDynamic(this, &UPaxDesignerPanel::HandleSaveDesign);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Save))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}
		}
	}

	return Super::RebuildWidget();
}

void UPaxDesignerPanel::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		RebuildWidget();
	}
}

void UPaxDesignerPanel::Refresh()
{
	if (BodyText == nullptr)
	{
		return;
	}

	BodyText->SetText(FText::FromString(FString::Printf(
		TEXT("Rumpf: Korvette (2 Plaetze, Energie 4)\nModule: %d/2\nDesigns gespeichert: %d"),
		SelectedModuleIds.Num(),
		(Session != nullptr) ? static_cast<int32>(Session->GetState().Designs.size()) : 0)));
}

void UPaxDesignerPanel::HandleAddModule()
{
	if (SelectedModuleIds.Num() >= 2)
	{
		return; // Korvette: 2 Plaetze
	}
	SelectedModuleIds.Add(1); // Kinetik-Batterie
	Refresh();
}

void UPaxDesignerPanel::HandleSaveDesign()
{
	if (Session == nullptr)
	{
		return;
	}

	TArray<int32> Modules = SelectedModuleIds;
	if (Modules.Num() == 0)
	{
		Modules.Add(1);
	}
	Session->SetDesign(2, Modules); // 2 = Korvette
	Refresh();
}

// --- UPaxDiplomacyPanel ----------------------------------------------------

TSharedRef<SWidget> UPaxDiplomacyPanel::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DiplomacyRoot"));
		WidgetTree->RootWidget = Canvas;

		UPanelWidget* Panel = PaxHudFactory::MakeVertical(WidgetTree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, Panel, 1480.0f, 730.0f, 420.0f, 280.0f))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame, 1480.0f, 730.0f, 420.0f, 280.0f);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, 1480.0f, 730.0f, 420.0f, 280.0f);
		}
		Root = Panel;

		if (UVerticalBox* Box = AsBox(Panel))
		{
			AddPanelHeading(WidgetTree, Box, TEXT("DIPLOMATIE"));
			BodyText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Diplomatischer Status"), EPaxTextRole::Body, EPaxColorRole::TextPrimary);
			if (BodyText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(BodyText))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			GiftButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Geschenk (10 Einfluss)"));
			if (GiftButton != nullptr)
			{
				GiftButton->OnClicked.AddDynamic(this, &UPaxDiplomacyPanel::HandleGift);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(GiftButton))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}

			EspionageButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Spionage (30 Einfluss)"));
			if (EspionageButton != nullptr)
			{
				EspionageButton->OnClicked.AddDynamic(this, &UPaxDiplomacyPanel::HandleEspionage);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(EspionageButton))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}

			WarButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Krieg erklaeren"));
			if (WarButton != nullptr)
			{
				WarButton->OnClicked.AddDynamic(this, &UPaxDiplomacyPanel::HandleWar);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(WarButton))
				{
					FSlateChildSize Size;
					Size.SizeRule = ESlateSizeRule::Automatic;
					VSlot->SetSize(Size);
				}
			}
		}
	}

	return Super::RebuildWidget();
}

void UPaxDiplomacyPanel::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		RebuildWidget();
	}
}

void UPaxDiplomacyPanel::Refresh()
{
	if (BodyText == nullptr || Session == nullptr)
	{
		return;
	}

	const FPaxGameState& State = Session->GetState();
	BodyText->SetText(FText::FromString(FString::Printf(
		TEXT("Relation: %d\nEinfluss: %d\nSpionage: %s"),
		State.Diplomacy.Relation,
		State.Resources.Influence,
		State.LastEspionageSucceeded ? TEXT("erfolgreich") : TEXT("offen"))));
}

void UPaxDiplomacyPanel::HandleGift()
{
	if (Session == nullptr)
	{
		return;
	}
	Session->DiplomacyAction(0, 1, 10);
	Refresh();
}

void UPaxDiplomacyPanel::HandleEspionage()
{
	if (Session == nullptr)
	{
		return;
	}
	Session->DiplomacyAction(2, 1, 30);
	Session->GetMutableState().ApplyEspionageOutcome(0, 1);
	Refresh();
}

void UPaxDiplomacyPanel::HandleWar()
{
	if (Session == nullptr)
	{
		return;
	}
	Session->DiplomacyAction(3, 1, 0);
	Refresh();
}
