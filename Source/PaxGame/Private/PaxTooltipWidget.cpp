#include "PaxTooltipWidget.h"

#include "PaxUiTheme.h"

void UPaxTooltipWidget::SetSource(UWidget* InSource)
{
    Source = InSource;
}

TSharedRef<SWidget> UPaxTooltipWidget::RebuildWidget()
{
    const TWeakObjectPtr<UPaxTooltipWidget> WeakThis(this);
    return FPaxUiTheme::MakeToolTipContent(TAttribute<FText>::CreateLambda([WeakThis]()
    {
        const UPaxTooltipWidget* Tooltip = WeakThis.Get();
        const UWidget* Owner = Tooltip ? Tooltip->GetSource() : nullptr;
        return Owner ? Owner->GetToolTipText() : FText::GetEmpty();
    }));
}
