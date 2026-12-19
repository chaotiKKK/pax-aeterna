#include "PaxAppShellWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Framework/Application/SlateApplication.h"
#include "PaxCampaignSubsystem.h"
#include "PaxHullPanel.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "PaxTacticalHudWidget.h"
#include "PaxUiTheme.h"

namespace
{
bool VisibleInActiveBranch(UWidget* Widget)
{
    for (auto* Branch = Widget; Branch; Branch = Branch->GetParent())
    {
        if (!Branch->IsVisible() || !Branch->GetIsEnabled()) { return false; }
        const auto* Switcher = Cast<UWidgetSwitcher>(Branch->GetParent());
        if (Switcher && Switcher->GetActiveWidget()!=Branch) { return false; }
    }
    return true;
}

void VisitWidgets(UWidget* Root,TFunctionRef<void(UWidget*)> Visit)
{
    if (!Root) { return; }
    UWidgetTree::ForWidgetAndChildren(Root,[&](UWidget* Widget)
    {
        if (!VisibleInActiveBranch(Widget)) { return; }
        Visit(Widget);
        if (const auto* Embedded=Cast<UUserWidget>(Widget); Embedded&&Embedded->WidgetTree)
        { VisitWidgets(Embedded->WidgetTree->RootWidget.Get(),Visit); }
    });
}

bool IsControllerFocusCandidate(UWidget* Widget)
{
    return Widget->IsA<UButton>() || Widget->IsA<UComboBoxString>() || Widget->IsA<UEditableTextBox>();
}

void GiveFocus(UPaxAppShellWidget* Shell,UWidget* Target)
{
    if (!Target || !FSlateApplication::IsInitialized()) { return; }
    if (auto* Player=Shell->GetOwningPlayer(); Player&&Shell->IsInViewport()) { Target->SetUserFocus(Player); }
    else if (FSlateApplication::Get().GetKeyboardFocusedWidget())
    { FSlateApplication::Get().SetKeyboardFocus(Target->TakeWidget()); }
}

const TCHAR* KeyRows[]={
    TEXT("1234567890.-:"),TEXT("qwertzuiopü@"),TEXT("asdfghjklöä_"),TEXT("yxcvbnmß/?+")
};

FText KeyCaption(int32 Code,bool bUppercase)
{
    const TCHAR Character=static_cast<TCHAR>(Code);
    return FText::FromString(FString::Chr(bUppercase?FChar::ToUpper(Character):Character));
}
}

bool UPaxAppShellWidget::IsGamepadModalOpen() const
{
    return (GamepadTextLayer&&GamepadTextLayer->IsVisible()) || (ModalFrame&&ModalFrame->IsVisible());
}

void UPaxAppShellWidget::SetGamepadPresentation(bool bActive,bool bMapControls)
{
    if (bGamepadPresentation==bActive && bGamepadMapPresentation==bMapControls) { return; }
    bGamepadPresentation=bActive;
    bGamepadMapPresentation=bMapControls;
    RefreshGamepadHelp();
}

void UPaxAppShellWidget::RefreshGamepadHelp()
{
    if (!WidgetTree || !bGamepadPresentation || bStudioIntroActive)
    {
        if (GamepadHelpText) { GamepadHelpText->SetVisibility(ESlateVisibility::Collapsed); }
        return;
    }
    if (!GamepadHelpText)
    {
        auto* Root=Cast<UOverlay>(WidgetTree->RootWidget.Get());
        if (!Root) { return; }
        GamepadHelpText=Text(nullptr,FString(),12,true);
        GamepadHelpText->SetAutoWrapText(false);
        GamepadHelpText->SetShadowColorAndOpacity(FLinearColor::Black);
        GamepadHelpText->SetShadowOffset(FVector2D(1,1));
        auto* Hint=Root->AddChildToOverlay(GamepadHelpText);
        Hint->SetHorizontalAlignment(HAlign_Right);
        Hint->SetVerticalAlignment(VAlign_Bottom);
        Hint->SetPadding(FMargin(8,8,12,8));
    }
    const TCHAR* Caption= bGamepadMapPresentation
        ? TEXT("R-Stick Cursor  ·  A Auswahl  ·  X Befehl  ·  LB/RB Zoom  ·  B Menüfokus")
        : CurrentScreen==EPaxAppScreen::Research
            ? TEXT("Steuerkreuz Auswahl  ·  A Öffnen  ·  Y Forschungsbaum  ·  X Texteingabe  ·  B Zurück")
            : CurrentScreen>=EPaxAppScreen::Galaxy
                ? TEXT("A Öffnen  ·  B Zurück  ·  LB/RB Bereiche  ·  X Texteingabe  ·  Menü Pause")
                : TEXT("Steuerkreuz Navigation  ·  A Öffnen  ·  B Zurück  ·  X Texteingabe");
    const FString LocalizedCaption=FPaxLocalization::Translate(Caption);
    if (GamepadHelpText->GetText().ToString()!=LocalizedCaption) { GamepadHelpText->SetText(FText::FromString(LocalizedCaption)); }
    if (GamepadHelpText->GetVisibility()!=ESlateVisibility::HitTestInvisible) { GamepadHelpText->SetVisibility(ESlateVisibility::HitTestInvisible); }
}

void UPaxAppShellWidget::FocusGamepadControls(bool bForce)
{
    if (!WidgetTree || bStudioIntroActive || !FSlateApplication::IsInitialized()) { return; }
    UWidget* Scope=nullptr;
    if (GamepadTextLayer&&GamepadTextLayer->IsVisible()) { Scope=GamepadTextLayer.Get(); }
    else if (ModalFrame&&ModalFrame->IsVisible()) { Scope=ModalHost.Get(); }
    else if (bPlanetDirectoryOpen) { Scope=PlanetDirectoryFrame.Get(); }
    else { Scope=Bodies.FindRef(CurrentScreen).Get(); }
    if (!bForce && (IsGamepadModalOpen() ? Scope&&Scope->HasFocusedDescendants() : HasFocusedDescendants())) { return; }

    UWidget* Candidate=nullptr;
    VisitWidgets(Scope,[&](UWidget* Widget)
    {
        if (!Candidate&&IsControllerFocusCandidate(Widget)&&Widget->TakeWidget()->SupportsKeyboardFocus()) { Candidate=Widget; }
    });
    if (!Candidate && CurrentScreen>=EPaxAppScreen::Galaxy) { Candidate=NavigationButtons.FindRef(static_cast<int32>(CurrentScreen)).Get(); }
    GiveFocus(this,Candidate ? Candidate : this);
}

bool UPaxAppShellWidget::CycleGamepadWorkspace(int32 Direction)
{
    if (CurrentScreen<EPaxAppScreen::Galaxy || !Direction || IsGamepadModalOpen() || HasEditingInteraction()) { return false; }
    const EPaxAppScreen Tabs[]={EPaxAppScreen::Galaxy,EPaxAppScreen::Planet,EPaxAppScreen::Research,EPaxAppScreen::Shipyard,
        EPaxAppScreen::Fleet,EPaxAppScreen::Battle,EPaxAppScreen::Empire};
    for (int32 Index=0; Index<UE_ARRAY_COUNT(Tabs); ++Index)
    {
        if (Tabs[Index]!=CurrentScreen) { continue; }
        const int32 Step=Direction<0 ? -1 : 1;
        ShowScreen(Tabs[(Index+Step+UE_ARRAY_COUNT(Tabs))%UE_ARRAY_COUNT(Tabs)]);
        return true;
    }
    return false;
}

bool UPaxAppShellWidget::HandleGamepadBack()
{
    if (GamepadTextLayer&&GamepadTextLayer->IsVisible()) { CloseGamepadTextEntry(false); return true; }
    bool bPopup=false;
    if (WidgetTree) { VisitWidgets(WidgetTree->RootWidget.Get(),[&](UWidget* Widget)
    {
        if (const auto* Choice=Cast<UComboBoxString>(Widget); Choice&&Choice->IsOpen()) { bPopup=true; }
    }); }
    if (bPopup && FSlateApplication::IsInitialized()) { FSlateApplication::Get().DismissAllMenus(); return true; }
    if (DismissCampaignOutcomeIfOpen()) { return true; }
    if (ModalFrame&&ModalFrame->IsVisible()) { CloseModal(); return true; }
    if (auto* Tactical=WidgetTree?Cast<UPaxTacticalHudWidget>(WidgetTree->FindWidget(TEXT("CampaignTacticalHud"))):nullptr)
    { if (Tactical->DismissTargetPicker()) { return true; } }
    if (bPlanetDirectoryOpen) { SetPlanetDirectoryOpen(false); FocusGamepadControls(true); return true; }
    if (CurrentScreen==EPaxAppScreen::Research && ResearchGraph && ResearchGraph->HasAnyUserFocus())
    { FocusGamepadControls(true); return true; }
    if (CurrentScreen>=EPaxAppScreen::Galaxy && NavigateWorkspaceBack()) { return true; }
    const bool bCanResume=Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized();
    if (CurrentScreen==EPaxAppScreen::Title && bCanResume)
    { ShowScreen(ReturnScreen>=EPaxAppScreen::Galaxy ? ReturnScreen : EPaxAppScreen::Galaxy); return true; }
    if (CurrentScreen>EPaxAppScreen::Title && CurrentScreen<EPaxAppScreen::Galaxy
        && CurrentScreen!=EPaxAppScreen::NewGame && bCanResume && MenuReturnScreen>=EPaxAppScreen::Galaxy)
    { ShowScreen(MenuReturnScreen); return true; }
    if (CurrentScreen!=EPaxAppScreen::Title) { ShowScreen(EPaxAppScreen::Title); }
    return true;
}

void UPaxAppShellWidget::FocusGamepadResearchCanvas()
{
    if (CurrentScreen!=EPaxAppScreen::Research || !ResearchGraph || IsGamepadModalOpen()) { return; }
    if (ResearchGraph->HasAnyUserFocus()) { FocusGamepadControls(true); return; }
    if(ResearchGraphTab) { HandleResearchAction(ResearchGraphTab); }
    GiveFocus(this,ResearchGraph.Get());
}

bool UPaxAppShellWidget::OpenGamepadTextEntry()
{
    if (!WidgetTree || (GamepadTextLayer&&GamepadTextLayer->IsVisible())) { return false; }
    UEditableTextBox* Edit=nullptr;
    VisitWidgets(WidgetTree->RootWidget.Get(),[&](UWidget* Widget)
    {
        if (auto* Candidate=Cast<UEditableTextBox>(Widget); Candidate&&!Candidate->GetIsReadOnly()&&
            (Candidate->HasAnyUserFocus()||Candidate->HasFocusedDescendants())) { Edit=Candidate; }
    });
    auto* Root=Cast<UOverlay>(WidgetTree->RootWidget.Get());
    if (!Edit || !Root) { return false; }
    if (!GamepadTextLayer)
    {
        GamepadTextLayer=WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(),TEXT("ControllerTextKeyboard"));
        auto* Layer=Root->AddChildToOverlay(GamepadTextLayer);
        Layer->SetHorizontalAlignment(HAlign_Fill);Layer->SetVerticalAlignment(VAlign_Fill);
        auto* Dimmer=WidgetTree->ConstructWidget<UImage>();
        Dimmer->SetBrush(FSlateColorBrush(FLinearColor(0,0,0,.72f)));
        auto* Cover=GamepadTextLayer->AddChildToOverlay(Dimmer);
        Cover->SetHorizontalAlignment(HAlign_Fill);Cover->SetVerticalAlignment(VAlign_Fill);

        auto* Hull=WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(Hull,true);
        Hull->SetPadding(FMargin(10));
        auto* HullLayer=GamepadTextLayer->AddChildToOverlay(Hull);
        HullLayer->SetHorizontalAlignment(HAlign_Center);HullLayer->SetVerticalAlignment(VAlign_Center);
        auto* Body=WidgetTree->ConstructWidget<UVerticalBox>();Hull->SetContent(Body);
        Heading(Body,TEXT("Texteingabe"),TEXT("Mit dem Steuerkreuz wählen, mit A eingeben. B bricht ab."));
        GamepadTextReadout=Text(Body,FString(),15);
        GamepadTextReadout->SetAutoWrapText(false);
        GamepadTextReadout->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        for (const TCHAR* RowKeys : KeyRows)
        {
            auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();
            Body->AddChildToVerticalBox(Row);
            for (const TCHAR* Character=RowKeys;*Character;++Character)
            {
                auto* Key=Button(MenuActionCell(Row),FString::Chr(*Character),TEXT("PadTextKey"),*Character);
                GamepadTextKeys.Add(Key);
                if (!GamepadKeyboardFirstKey) { GamepadKeyboardFirstKey=Key; }
            }
        }
        auto* Commands=WidgetTree->ConstructWidget<UHorizontalBox>();
        Body->AddChildToVerticalBox(Commands);
        Button(MenuActionCell(Commands),TEXT("Groß/Klein"),TEXT("PadTextCase"));
        Button(MenuActionCell(Commands),TEXT("Leerzeichen"),TEXT("PadTextSpace"));
        Button(MenuActionCell(Commands),TEXT("Löschen"),TEXT("PadTextDelete"));
        Button(MenuActionCell(Commands),TEXT("Übernehmen"),TEXT("PadTextApply"));
    }
    GamepadTextTarget=Edit;
    GamepadTextDraft=Edit->GetText().ToString();
    GamepadTextReadout->SetText(FText::FromString(GamepadTextDraft));
    GamepadTextLayer->SetVisibility(ESlateVisibility::Visible);
    FadeWorkspace(GamepadTextLayer.Get());
    GiveFocus(this,GamepadKeyboardFirstKey.Get());
    return true;
}

void UPaxAppShellWidget::CloseGamepadTextEntry(bool bAccept)
{
    auto* Target=GamepadTextTarget.Get();
    GamepadTextTarget.Reset();
    if (Target&&bAccept) { Target->SetText(FText::FromString(GamepadTextDraft)); }
    GamepadTextDraft.Reset();
    // Focus is handed back only once the keypad has finished fading out.
    TWeakObjectPtr<UWidget> FocusTarget(Target);
    CloseSurface(GamepadTextLayer, EPaxMotion::PanelClose, [this, FocusTarget]()
    {
        if (auto* Widget = FocusTarget.Get(); Widget && VisibleInActiveBranch(Widget)) { GiveFocus(this, Widget); }
        else { FocusGamepadControls(true); }
    });
}

bool UPaxAppShellWidget::HandleGamepadTextAction(UPaxShellActionButton* Control)
{
    if (!GamepadTextLayer || !GamepadTextLayer->IsVisible()) { return false; }
    const FName Action=Control->Action;
    if (Action==TEXT("PadTextApply")) { CloseGamepadTextEntry(true); return true; }
    if (Action==TEXT("PadTextCase"))
    {
        bGamepadUppercase=!bGamepadUppercase;
        for (const auto& Key : GamepadTextKeys)
        {
            if (auto* Label=Cast<UTextBlock>(Key->GetContent())) { Label->SetText(KeyCaption(Key->Id,bGamepadUppercase)); }
        }
    }
    else if (Action==TEXT("PadTextDelete")) { if (!GamepadTextDraft.IsEmpty()) { GamepadTextDraft.LeftChopInline(1); } }
    else if (GamepadTextDraft.Len()<256)
    {
        if (Action==TEXT("PadTextSpace")) { GamepadTextDraft.AppendChar(TEXT(' ')); }
        else if (Action==TEXT("PadTextKey")) { GamepadTextDraft+=KeyCaption(Control->Id,bGamepadUppercase).ToString(); }
    }
    GamepadTextReadout->SetText(FText::FromString(GamepadTextDraft));
    return true;
}
