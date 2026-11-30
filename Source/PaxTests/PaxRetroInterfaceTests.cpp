#include "Misc/AutomationTest.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRetroTransitionTest,"Pax.Campaign.UI.RetroTransitionsPreserveControlGeometry",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxRetroTransitionTest::RunTest(const FString&)
{
    if(!GEngine||!FSlateApplication::IsInitialized())return false;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT {GEngine->GameUserSettings=PreviousSettings.Get();};
    for(int32 Theme=0;Theme<2;++Theme)
    {
        Settings->SetInterfaceTheme(Theme);Settings->SetReducedMenuMotion(false);
        TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
        TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
        TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
        if(!TestNotNull(TEXT("Actual shared game shell"),Shell.Get()))return false;
        Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
        const auto Window=SNew(SVirtualWindow).Size(FVector2D(1280,720));
        Window->SetIsFocusable(true);
        Window->SetContent(Shell->TakeWidget());
        auto& Slate=FSlateApplication::Get();const auto PreviousFocus=Slate.GetKeyboardFocusedWidget();
        Slate.RegisterVirtualWindow(Window);
        ON_SCOPE_EXIT {Slate.ClearKeyboardFocus();Slate.UnregisterVirtualWindow(Window);if(PreviousFocus)Slate.SetKeyboardFocus(PreviousFocus);};
        const FVector2D CachedBeforeShow = Shell->GetCachedGeometry().GetLocalSize();
        Shell->ShowScreen(EPaxAppScreen::NewGame);Window->SlatePrepass(1.f);
        AddInfo(FString::Printf(TEXT("Retro fade Theme %d: shell cached before ShowScreen %.1fx%.1f, after prepass %.1fx%.1f"),
            Theme, CachedBeforeShow.X, CachedBeforeShow.Y,
            Shell->GetCachedGeometry().GetLocalSize().X, Shell->GetCachedGeometry().GetLocalSize().Y));
        auto* Seed=Cast<UEditableTextBox>(Shell->GetWidgetFromName(TEXT("SetupSeed")));
        if(!TestNotNull(TEXT("Real setup seed field"),Seed))return false;
        const auto SeedSlate=Seed->TakeWidget();
        Slate.SetKeyboardFocus(SeedSlate);
        const auto Focus=Slate.GetKeyboardFocusedWidget();
        if(!TestTrue(TEXT("Real keyboard focus has reached the editable seed"),
            Focus.IsValid()&&(Seed->HasAnyUserFocus()||Seed->HasFocusedDescendants())))return false;
        const auto GeometryFor=[&Slate](UWidget* Widget)->TOptional<FGeometry>
        {
            const auto SlateWidget=Widget->TakeWidget();
            FWidgetPath Path;
            if(!Slate.GeneratePathToWidgetUnchecked(SlateWidget,Path))return {};
            const auto Arranged=Path.FindArrangedWidget(SlateWidget);
            return Arranged.IsSet()?TOptional<FGeometry>(Arranged->Geometry):TOptional<FGeometry>();
        };
        const auto SameGeometry=[](const TOptional<FGeometry>& Before,const TOptional<FGeometry>& After)
        {
            if(!Before.IsSet()||!After.IsSet())return false;
            const FVector2D BeforeOrigin=Before->LocalToAbsolute(FVector2D::ZeroVector);
            const FVector2D AfterOrigin=After->LocalToAbsolute(FVector2D::ZeroVector);
            return Before->GetLocalSize().Equals(After->GetLocalSize(),.01)&&BeforeOrigin.Equals(AfterOrigin,.01);
        };
        const auto FieldGeometry=GeometryFor(Seed);
        if(!TestTrue(TEXT("The focused field has real arranged bounds"),FieldGeometry.IsSet()
            &&FieldGeometry->GetLocalSize().X>0.&&FieldGeometry->GetLocalSize().Y>0.))return false;
        const auto Viewport=FGeometry::MakeRoot(FVector2D(1280,720),FSlateLayoutTransform());
        TArray<TPair<UWidget*,float>> Translucent;
        Shell->WidgetTree->ForEachWidget([&](UWidget* Widget)
        {if(Widget->GetRenderOpacity()>0.f&&Widget->GetRenderOpacity()<1.f)Translucent.Emplace(Widget,Widget->GetRenderOpacity());});
        Shell->NativeTick(Viewport,.08f);
        UWidget* MovingSurface=nullptr;
        for(const auto& Candidate:Translucent)if(Candidate.Key->GetRenderOpacity()>Candidate.Value+.01f){MovingSurface=Candidate.Key;break;}
        if(!TestNotNull(TEXT("A real screen transition reaches an intermediate paint-opacity state"),MovingSurface))return false;
        const float Middle=MovingSurface->GetRenderOpacity();
        TestTrue(TEXT("Transition remains visible and is still progressing"),Middle>0.f&&Middle<1.f);
        Shell->NativeTick(Viewport,.10f);Window->SlatePrepass(1.f);
        TestTrue(TEXT("The actual surface settles fully opaque"),FMath::IsNearlyEqual(MovingSurface->GetRenderOpacity(),1.f));
        const auto DescribeGeometry = [](const TOptional<FGeometry>& Geometry)
        {
            if (!Geometry.IsSet()) { return FString(TEXT("none")); }
            const FVector2D Origin = Geometry->LocalToAbsolute(FVector2D::ZeroVector);
            const FVector2D Size = Geometry->GetLocalSize();
            return FString::Printf(TEXT("size %.2fx%.2f at %.2f,%.2f"), Size.X, Size.Y, Origin.X, Origin.Y);
        };
        const auto AfterGeometry = GeometryFor(Seed);
        const bool bSameWidget = Seed == Shell->GetWidgetFromName(TEXT("SetupSeed"));
        const bool bSameGeometry = SameGeometry(FieldGeometry, AfterGeometry);
        const bool bSameKeyboardFocus = Slate.GetKeyboardFocusedWidget() == Focus;
        const bool bSeedHasFocus = Seed->HasAnyUserFocus() || Seed->HasFocusedDescendants();
        AddInfo(FString::Printf(TEXT("Retro fade Theme %d: sameWidget %d, sameGeometry %d, sameKeyboardFocus %d, seedHasFocus %d; before [%s] after [%s]"),
            Theme, bSameWidget, bSameGeometry, bSameKeyboardFocus, bSeedHasFocus,
            *DescribeGeometry(FieldGeometry), *DescribeGeometry(AfterGeometry)));
        TestTrue(TEXT("Fade retains the original editable control, arranged geometry and keyboard focus"),
            bSameWidget && bSameGeometry && bSameKeyboardFocus && bSeedHasFocus);

        Shell->ShowScreen(EPaxAppScreen::Title);
        UPaxShellActionButton* Quit=nullptr;
        Shell->WidgetTree->ForEachWidget([&](UWidget* Widget)
        {
            if(auto* Action=Cast<UPaxShellActionButton>(Widget);Action&&Action->Action==TEXT("AskQuit"))Quit=Action;
        });
        if(!TestNotNull(TEXT("Real title action opens confirmation"),Quit))return false;
        Quit->OnClicked.Broadcast();
        Window->SlatePrepass(1.f);
        auto* Modal=Shell->GetWidgetFromName(TEXT("ShellConfirmation"));
        if(!TestTrue(TEXT("The actual confirmation opens with paint opacity below one"),
            Modal&&Modal->IsVisible()&&Shell->IsGamepadModalOpen()&&Modal->GetRenderOpacity()<1.f))return false;
        const float EntryOpacity=Modal->GetRenderOpacity();
        const auto ModalGeometry=GeometryFor(Modal);
        Shell->NativeTick(Viewport,.08f);
        TestTrue(TEXT("The real confirmation progresses without moving its bounds"),
            Modal->GetRenderOpacity()>EntryOpacity&&Modal->GetRenderOpacity()<1.f&&SameGeometry(ModalGeometry,GeometryFor(Modal)));
        Shell->NativeTick(Viewport,.10f);
        TestTrue(TEXT("The original confirmation settles at full opacity"),
            Modal==Shell->GetWidgetFromName(TEXT("ShellConfirmation"))&&Modal->IsVisible()
            &&FMath::IsNearlyEqual(Modal->GetRenderOpacity(),1.f)&&SameGeometry(ModalGeometry,GeometryFor(Modal)));

        Settings->SetReducedMenuMotion(true);Shell->ShowScreen(EPaxAppScreen::Options);
        TArray<TPair<UWidget*,float>> Reduced;
        Shell->WidgetTree->ForEachWidget([&](UWidget* Widget){Reduced.Emplace(Widget,Widget->GetRenderOpacity());});
        Shell->NativeTick(Viewport,.08f);
        bool bAnyMotion=false;for(const auto& Value:Reduced)bAnyMotion|=!FMath::IsNearlyEqual(Value.Key->GetRenderOpacity(),Value.Value);
        TestFalse(TEXT("Reduced motion performs the page change without a timed opacity animation"),bAnyMotion);
        Shell->ShowScreen(EPaxAppScreen::Title);
        Quit->OnClicked.Broadcast();
        TestTrue(TEXT("Reduced motion opens the real confirmation fully opaque immediately"),
            Modal->IsVisible()&&FMath::IsNearlyEqual(Modal->GetRenderOpacity(),1.f));
        TestEqual(TEXT("Paint-only transitions cannot create or begin a campaign"),Session->HasActiveGame(),false);
    }
    return true;
}
