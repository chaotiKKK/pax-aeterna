#include "PaxNetSessionWidget.h"

#include "PaxHudFactory.h"
#include "PaxUiStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/World.h"
#include "Logging/LogMacros.h"

TSharedRef<SWidget> UPaxNetSessionWidget::RebuildWidget()
{
	if (WidgetTree == nullptr)
	{
		return Super::RebuildWidget();
	}

	if (WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NetRoot"));
		WidgetTree->RootWidget = Canvas;

		UPanelWidget* Panel = PaxHudFactory::MakeVertical(WidgetTree);
		if (UBorder* Frame = PaxHudFactory::MakePanelFrame(WidgetTree, Panel, 420.0f, 300.0f, 520.0f, 280.0f))
		{
			Canvas->AddChild(Frame);
			PaxHudFactory::Place(Frame,420.f,300.f,520.f,280.f);
		}
		else
		{
			Canvas->AddChild(Panel);
			PaxHudFactory::Place(Panel, 420.0f, 300.0f, 520.0f, 280.0f);
		}
		Root = Panel;

		if (UVerticalBox* Box = Cast<UVerticalBox>(Panel))
		{
			if (UTextBlock* Title = PaxHudFactory::MakeStyledText(WidgetTree, TEXT("Pax Aeterna - LAN"),
				EPaxTextRole::Header, EPaxColorRole::TextPrimary))
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Title))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
				}
			}

			IpBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("IpBox"));
			if (IpBox != nullptr)
			{
				IpBox->SetHintText(FText::FromString(TEXT("IP-Adresse (z. B. 192.168.0.10)")));
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(IpBox))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
				}
			}

			HostButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Hosten"));
			if (HostButton != nullptr)
			{
				HostButton->OnClicked.AddDynamic(this, &UPaxNetSessionWidget::HandleHost);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(HostButton))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}

			JoinButton = PaxHudFactory::MakeStyledButton(WidgetTree, TEXT("Beitreten"));
			if (JoinButton != nullptr)
			{
				JoinButton->OnClicked.AddDynamic(this, &UPaxNetSessionWidget::HandleJoin);
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(JoinButton))
				{
					VSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}

			StatusText = PaxHudFactory::MakeStyledText(WidgetTree, TEXT(""),
				EPaxTextRole::Caption, EPaxColorRole::TextSecondary);
			if (StatusText != nullptr)
			{
				if (UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(StatusText))
				{
					VSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
				}
			}
		}
	}

	return Super::RebuildWidget();
}

void UPaxNetSessionWidget::EnsureBuilt()
{
	if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
	{
		RebuildWidget();
	}
}

void UPaxNetSessionWidget::HandleHost()
{
	// Host: Listen-Server auf der Standardkarte.
	const FString Map = FString::Printf(TEXT("%s?listen"), *GetWorld()->GetMapName());
	if (UWorld* World = GetWorld())
	{
		World->ServerTravel(Map);
	}
	SetStatus(TEXT("Host gestartet - warte auf Gaste..."));
	UE_LOG(LogTemp, Log, TEXT("PaxNet: Host gestartet (%s)"), *Map);
}

void UPaxNetSessionWidget::HandleJoin()
{
	const FString Ip = (IpBox != nullptr) ? IpBox->GetText().ToString() : FString();
	if (Ip.IsEmpty())
	{
		SetStatus(TEXT("Bitte IP-Adresse eingeben."));
		return;
	}

	// Status zuerst - bleibt auch ohne echten Viewport (Automation) stehen.
	SetStatus(FString::Printf(TEXT("Verbinde zu %s ..."), *Ip));
	UE_LOG(LogTemp, Log, TEXT("PaxNet: Beitritt zu %s"), *Ip);

	// Reise nur mit echtem Spiel-Viewport (im Editor-Test ohne Viewport nicht).
	UWorld* World = GetWorld();
	if (World != nullptr && World->GetGameViewport() != nullptr)
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->ClientTravel(Ip, ETravelType::TRAVEL_Absolute);
		}
	}
}

void UPaxNetSessionWidget::SetStatus(const FString& Text)
{
	if (StatusText != nullptr)
	{
		StatusText->SetText(FText::FromString(Text));
	}
}
