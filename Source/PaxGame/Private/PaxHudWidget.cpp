#include "PaxHudWidget.h"

#include "PaxHudFactory.h"
#include "PaxSession.h"
#include "PaxInfoPanels.h"
#include "PaxUiStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

TSharedRef<SWidget> UPaxHudWidget::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HudRoot"));
		WidgetTree->RootWidget = Canvas;

		// Obere Leiste: Ressourcen | Zyklus | Button (Task 5/M7: Panel-Rahmen + Typo-Skala).
		if (UPanelWidget* TopBar = PaxHudFactory::MakeVertical(WidgetTree))
		{
			if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, TopBar, 20.0f, 18.0f, 1880.0f, 90.0f))
			{
				Canvas->AddChild(Frame);
				PaxHudFactory::Place(Frame, 20.0f, 18.0f, 1880.0f, 90.0f);
			}
			else
			{
				Canvas->AddChild(TopBar);
				PaxHudFactory::Place(TopBar, 20.0f, 18.0f, 1880.0f, 90.0f);
			}

			if (UVerticalBox* Box = Cast<UVerticalBox>(TopBar))
			{
				if (UTextBlock* Heading = PaxHudFactory::MakeStyledText(WidgetTree,
					TEXT("PAX AETERNA  /  IMPERIALE KOMMANDOZENTRALE"), EPaxTextRole::Caption, EPaxColorRole::Concordia))
				{
					Box->AddChildToVerticalBox(Heading);
				}
				if (UPanelWidget* Line = PaxHudFactory::MakeHorizontal(WidgetTree))
				{
					Box->AddChildToVerticalBox(Line);

					if (UHorizontalBox* Row = Cast<UHorizontalBox>(Line))
					{
						ResourceText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("E 0  L 0  I 0  F 0"), EPaxTextRole::Body, EPaxColorRole::TextPrimary);
						if (ResourceText != nullptr)
						{
							ResourceText->SetAutoWrapText(false);
							if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(ResourceText)))
							{
								HSlot->SetPadding(FMargin(0.0f, 2.0f, 16.0f, 0.0f));
								HSlot->SetVerticalAlignment(VAlign_Center);
							}
						}

						CycleText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Zyklus 1"), EPaxTextRole::Body, EPaxColorRole::TextSecondary);
						if (CycleText != nullptr)
						{
							CycleText->SetAutoWrapText(false);
							if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(CycleText)))
							{
								HSlot->SetPadding(FMargin(0.0f, 2.0f, 16.0f, 0.0f));
								HSlot->SetVerticalAlignment(VAlign_Center);
							}
						}

						EndTurnButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Zyklus beenden"));
						if (EndTurnButton != nullptr)
						{
							if (UTextBlock* Label = Cast<UTextBlock>(EndTurnButton->GetContent()))
							{
								Label->SetAutoWrapText(false);
							}
							EndTurnButton->OnClicked.AddDynamic(this, &UPaxHudWidget::HandleEndTurn);
							if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(EndTurnButton)))
							{
								FSlateChildSize Size;
								Size.SizeRule = ESlateSizeRule::Automatic;
								HSlot->SetSize(Size);
								HSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
								HSlot->SetVerticalAlignment(VAlign_Center);
							}
						}
					}
				}
			}
		}

		if (UTextBlock* Help = PaxHudFactory::MakeStyledText(WidgetTree,
			TEXT("Klick: Auswahl | Doppelklick/F: System | Pos1: Galaxie | Rechtsziehen: Orbit | Mitte: Verschieben | Rad: Zoom"),
			EPaxTextRole::Caption, EPaxColorRole::TextSecondary))
		{
			Canvas->AddChild(Help);
			PaxHudFactory::Place(Help, 396.0f, 1016.0f, 1068.0f, 44.0f);
		}
		Root = Canvas;
	}

	return Super::RebuildWidget();
}

void UPaxHudWidget::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		// RebuildWidget ist protected; der oeffentliche Einstieg fuer Tests/GameMode.
		RebuildWidget();
	}
}

void UPaxHudWidget::SetPanels(UPaxSystemPanel* InSystem, UPaxResearchPanel* InResearch,
	UPaxDesignerPanel* InDesigner, UPaxDiplomacyPanel* InDiplomacy)
{
	SystemPanel = InSystem;
	ResearchPanel = InResearch;
	DesignerPanel = InDesigner;
	DiplomacyPanel = InDiplomacy;
}

void UPaxHudWidget::ShowSystemPanel(int32 SystemId)
{
	if (SystemPanel != nullptr)
	{
		SystemPanel->ShowSystem(SystemId);
	}
}

void UPaxHudWidget::Refresh()
{
	if (Session == nullptr)
	{
		return;
	}

	if (ResourceText != nullptr)
	{
		ResourceText->SetText(FText::FromString(Session->GetResourceLine()));
	}
	if (CycleText != nullptr)
	{
		CycleText->SetText(FText::FromString(FString::Printf(TEXT("Zyklus %d"), Session->GetCycle())));
	}

	// Panels mit aktualisieren (Task 7/M4).
	if (SystemPanel != nullptr) { SystemPanel->Refresh(); }
	if (ResearchPanel != nullptr) { ResearchPanel->Refresh(); }
	if (DesignerPanel != nullptr) { DesignerPanel->Refresh(); }
	if (DiplomacyPanel != nullptr) { DiplomacyPanel->Refresh(); }
}

void UPaxHudWidget::HandleEndTurn()
{
	if (Session == nullptr)
	{
		return;
	}

	Session->EndCycle();
	Refresh();
}
