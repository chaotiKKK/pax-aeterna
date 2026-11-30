#include "PaxAppShellWidget.h"
#include "PaxSectorSurvivalMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/SizeBox.h"

void UPaxAppShellWidget::OpenSectorSurvivalMenu(UPaxShellActionButton* PreviousAction)
{
    if(!ModalHost||!ModalFrame||!GetOwningPlayer())return;
    ModalHost->ClearChildren();
    auto* Menu=CreateWidget<UPaxSectorSurvivalMenuWidget>(GetOwningPlayer(),UPaxSectorSurvivalMenuWidget::StaticClass());
    if(!Menu)return;
    Menu->SetIsFocusable(true);
    Menu->OnClose.BindUObject(this,&ThisClass::CloseModal,true);
    auto* Size=WidgetTree->ConstructWidget<USizeBox>();
    Size->SetMaxDesiredHeight(FMath::Clamp(static_cast<float>(LastLayoutSize.Y) - 84.f, 200.f, 600.f));
    Size->SetContent(Menu);
    ModalHost->AddChildToVerticalBox(Size);
    OpenModal(PreviousAction, Menu);
}
