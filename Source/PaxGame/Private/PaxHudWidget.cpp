#include "PaxHudWidget.h"

#include "PaxHudFactory.h"
#include "PaxSession.h"
#include "PaxInfoPanels.h"

#include "Blueprint/WidgetTree.h"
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

		// Obere Leiste: Ressourcen | Zyklus | Button.
		if (UPanelWidget* TopBar = PaxHudFactory::MakeVertical(WidgetTree))
		{
			Canvas->AddChild(TopBar);
			PaxHudFactory::Place(TopBar, 20.0f, 20.0f, 900.0f, 60.0f);

			if (UVerticalBox* Box = Cast<UVerticalBox>(TopBar))
			{
				if (UPanelWidget* Line = PaxHudFactory::MakeHorizontal(WidgetTree))
				{
					Box->AddChildToVerticalBox(Line);

					if (UHorizontalBox* Row = Cast<UHorizontalBox>(Line))
					{
						ResourceText = PaxHudFactory::MakeText(WidgetTree, TEXT("E 0  L 0  I 0  F 0"), 20, FLinearColor(0.9f, 0.9f, 0.9f));
						if (ResourceText != nullptr)
						{
							if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(ResourceText)))
							{
								HSlot->SetPadding(FMargin(0.0f, 6.0f, 16.0f, 0.0f));
							}
						}

						CycleText = PaxHudFactory::MakeText(WidgetTree, TEXT("Zyklus 1"), 20, FLinearColor(0.8f, 0.9f, 1.0f));
						if (CycleText != nullptr)
						{
							if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(CycleText)))
							{
								HSlot->SetPadding(FMargin(0.0f, 6.0f, 16.0f, 0.0f));
							}
						}

						EndTurnButton = PaxHudFactory::MakeButton(WidgetTree, TEXT("Zyklus beenden"));
						if (EndTurnButton != nullptr)
						{
							EndTurnButton->OnClicked.AddDynamic(this, &UPaxHudWidget::HandleEndTurn);
							if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Row->AddChildToHorizontalBox(EndTurnButton)))
							{
								FSlateChildSize Size;
								Size.SizeRule = ESlateSizeRule::Automatic;
								HSlot->SetSize(Size);
								HSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
							}
						}
					}
				}
			}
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