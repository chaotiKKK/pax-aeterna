#include "PaxChoiceRowWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "PaxTextBlock.h"
#include "PaxUiTheme.h"

void UPaxChoiceRowWidget::Configure(const FString& InText,bool bResearch)
{
    Text=InText;bResearchRow=bResearch;
    SetIsFocusable(false);
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

TSharedRef<SWidget> UPaxChoiceRowWidget::RebuildWidget()
{
    if(WidgetTree&&!WidgetTree->RootWidget)
    {
        auto* Label=WidgetTree->ConstructWidget<UPaxTextBlock>();
        FPaxUiTheme::ApplyText(Label,13);
        Label->SetText(FText::FromString(Text));
        FPaxUiTheme::SetToolTipText(Label, FText::FromString(Text));
        Label->SetAutoWrapText(bResearchRow);
        auto* Constraint=WidgetTree->ConstructWidget<USizeBox>();
        if(bResearchRow)
        {
            Label->SetWrapTextAt(212);
            Constraint->SetWidthOverride(212);
        }
        else
        {
            Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            Constraint->SetMaxDesiredWidth(290);
        }
        Constraint->SetContent(Label);WidgetTree->RootWidget=Constraint;
    }
    return Super::RebuildWidget();
}
