#include "PaxHudFactory.h"
#include "PaxShellActionButton.h"
#include "PaxHullPanel.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace PaxHudFactory
{
	UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color)
	{
		if (Tree == nullptr)
		{
			return nullptr;
		}

		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (Block == nullptr)
		{
			return nullptr;
		}

		Block->SetText(FText::FromString(Text));
		FSlateFontInfo Font = Block->GetFont();
		Font.Size = Size;
		Font.TypefaceFontName = TEXT("Roboto");
		Block->SetFont(Font);
		Block->SetColorAndOpacity(FSlateColor(Color));
		return Block;
	}

	UTextBlock* MakeStyledText(UWidgetTree* Tree, const FString& Text, EPaxTextRole Role, EPaxColorRole ColorRole)
	{
		if (Tree == nullptr)
		{
			return nullptr;
		}

		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (Block == nullptr)
		{
			return nullptr;
		}

		Block->SetText(FText::FromString(Text));
		UPaxUiStyleLibrary::ApplyText(Block, Role, ColorRole);
		Block->SetAutoWrapText(true);
		return Block;
	}

	UButton* MakeButton(UWidgetTree* Tree, const FString& Text)
	{
		if (Tree == nullptr)
		{
			return nullptr;
		}

		UButton* Button = Tree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass());
		if (Button == nullptr)
		{
			return nullptr;
		}

		if (UTextBlock* Label = MakeText(Tree, Text, 18, FLinearColor::White))
		{
			Button->AddChild(Label);
		}
		return Button;
	}

	UButton* MakeStyledButton(UWidgetTree* Tree, const FString& Text)
	{
		UButton* Button = MakeButton(Tree, Text);
		if (Button == nullptr)
		{
			return nullptr;
		}

		UPaxUiStyleLibrary::ApplyButton(Button);

		if (UTextBlock* Label = Cast<UTextBlock>(Button->GetContent()))
		{
			UPaxUiStyleLibrary::ApplyText(Label, EPaxTextRole::Body, EPaxColorRole::TextPrimary);
			Label->SetAutoWrapText(true);
			Label->SetJustification(ETextJustify::Center);
		}
		return Button;
	}

	UPanelWidget* MakeVertical(UWidgetTree* Tree)
	{
		if (Tree == nullptr)
		{
			return nullptr;
		}
		return Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	}

	UPanelWidget* MakeHorizontal(UWidgetTree* Tree)
	{
		if (Tree == nullptr)
		{
			return nullptr;
		}
		return Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	}

	UBorder* MakePanelFrame(UWidgetTree* Tree, UWidget* Content, float X, float Y, float Width, float Height)
	{
		if (Tree == nullptr || Content == nullptr)
		{
			return nullptr;
		}

		UBorder* Frame = Tree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass());
		if (Frame == nullptr)
		{
			return nullptr;
		}

		UPaxUiStyleLibrary::ApplyPanel(Frame);
		Frame->SetContent(Content);
		Frame->SetClipping(EWidgetClipping::ClipToBounds);
		// A Canvas slot only exists after AddChild. Callers apply Place again
		// after attachment; the early call only covers already-parented frames.
		Place(Frame, X, Y, Width, Height);
		return Frame;
	}

	void Place(UWidget* Widget, float X, float Y, float Width, float Height)
	{
		if (Widget == nullptr)
		{
			return;
		}

		if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			Slot->SetAutoSize(false);
			Slot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
			Slot->SetAlignment(FVector2D::ZeroVector);
			Slot->SetPosition(FVector2D(X, Y));
			Slot->SetSize(FVector2D(Width, Height));
		}
	}
}
