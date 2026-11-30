#include "Misc/AutomationTest.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxUiTheme.h"
#include "PaxUiTestSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Slate/WidgetRenderer.h"
#include "Components/Widget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/IToolTip.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    TSharedPtr<STextBlock> TooltipLabel(const TSharedRef<SWidget>& Widget,int32 Depth=0)
    {
        if(Depth>40)return nullptr;
        if(Widget->GetType()==TEXT("STextBlock"))return StaticCastSharedRef<STextBlock>(Widget);
        FChildren* Children=Widget->GetChildren();
        for(int32 Index=0;Children&&Index<Children->Num();++Index)
            if(auto Found=TooltipLabel(Children->GetChildAt(Index),Depth+1))return Found;
        return nullptr;
    }

    TSharedPtr<SBorder> TooltipSurface(const TSharedRef<SWidget>& Widget,int32 Depth=0)
    {
        if(Depth>40)return nullptr;
        if(Widget->GetType()==TEXT("SBorder"))
        {
            auto Border=StaticCastSharedRef<SBorder>(Widget);
            const FSlateBrush* Brush=Border->GetBorderImage();
            if(Brush&&Brush->DrawAs!=ESlateBrushDrawType::NoDrawType)return Border;
        }
        FChildren* Children=Widget->GetChildren();
        for(int32 Index=0;Children&&Index<Children->Num();++Index)
            if(auto Found=TooltipSurface(Children->GetChildAt(Index),Depth+1))return Found;
        return nullptr;
    }

    bool PaintTooltip(const TSharedRef<IToolTip>& Tooltip,const FString& File,TArray<FColor>& Pixels)
    {
        constexpr int32 Width=384,Height=144;
        TStrongObjectPtr<UTextureRenderTarget2D> Target(NewObject<UTextureRenderTarget2D>());
        Target->RenderTargetFormat=ETextureRenderTargetFormat::RTF_RGBA8;
        Target->ClearColor=FLinearColor::Black;Target->bForceLinearGamma=false;
        Target->InitAutoFormat(Width,Height);Target->UpdateResourceImmediate(true);
        FWidgetRenderer Renderer(false);Renderer.SetIsPrepassNeeded(true);
        for(int32 Frame=0;Frame<2;++Frame)
            Renderer.DrawWidget(Target.Get(),Tooltip->AsWidget(),FVector2D(Width,Height),0.f,false);
        FlushRenderingCommands();
        if(!Target->GameThread_GetRenderTargetResource()
            ||!Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)||Pixels.Num()!=Width*Height)return false;
        TArray64<uint8> Png;FImageUtils::PNGCompressImageArray(Width,Height,Pixels,Png);
        return !Png.IsEmpty()&&IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true)
            &&FFileHelper::SaveArrayToFile(Png,*File);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxThemedTooltipLifecycle,"Pax.Campaign.UI.ThemedTooltipLifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxThemedTooltipLifecycle::RunTest(const FString&)
{
    if(!GEngine||!FSlateApplication::IsInitialized())return false;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();Settings->SetInterfaceTheme(0);GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT{GEngine->GameUserSettings=PreviousSettings.Get();};
    const FSlateBrush* EditorBrush=FCoreStyle::Get().GetBrush(TEXT("ToolTip.BrightBackground"));
    const FSlateColor EditorTint=EditorBrush->TintColor;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("The real game shell exists"),Shell.Get()))return false;
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if(!TestTrue(TEXT("The real tooltip fixture starts a valid campaign"),Session->NewCampaign(Setup)))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);Session->SetAuthorityPause(true);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);FPaxScreenSwitchTestAccess::BeginFrame(*Shell);
    const TSharedRef<SWidget> Root=Shell->TakeWidget();Root->SlatePrepass(1.f);
    UWidget* Back=Shell->WidgetTree->FindWidget(TEXT("WorkspaceBackNav"));
    if(!TestTrue(TEXT("The actual left Back row has its source tooltip"),Back
        &&Back->GetToolTipText().ToString()==TEXT("Zum vorherigen Arbeitsbereich")&&Back->GetCachedWidget().IsValid()))return false;
    const auto BackTooltip=Back->GetCachedWidget()->GetToolTip();
    if(!TestTrue(TEXT("The real Back row provides a nonempty Slate tooltip"),BackTooltip.IsValid()&&!BackTooltip->IsEmpty()))return false;
    BackTooltip->AsWidget()->SlatePrepass(1.f);
    const auto BackSurface=TooltipSurface(BackTooltip->AsWidget());
    const auto BackLabel=TooltipLabel(BackTooltip->AsWidget());
    if(!TestTrue(TEXT("The actual tooltip has a painted surface and text"),BackSurface.IsValid()&&BackLabel.IsValid()))return false;
    // Native RED must stop here on the current unmodified source: the real
    // engine text-tooltip uses ToolTip.BrightBackground, not the Pax panel.
    if(!TestTrue(TEXT("The actual Back tooltip paints the game panel instead of the bright editor tooltip"),
        BackSurface->GetBorderImage()->TintColor.GetSpecifiedColor().Equals(FPaxUiTheme::PanelBrush().TintColor.GetSpecifiedColor(),.001f)))return false;
    TestTrue(TEXT("Back tooltip uses the game text colour"),BackLabel->GetColorAndOpacity().GetSpecifiedColor().Equals(FPaxUiTheme::Ivory(),.001f));
    TestTrue(TEXT("Back tooltip uses the ordinary readable game font"),BackLabel->GetFont()==FPaxUiTheme::Font(14));

    const FString First=TEXT("Äußere Hülle · Δ 42 % → bereit\nForschung: Übergröße bestätigt.");
    const FString Updated=TEXT("Bauauftrag abgeschlossen · 100 %\nNächste Flotte → Ozeanwelt; Größe × 2.");
    Shell->SetOrderFeedback(First);
    UWidget* Status=nullptr;TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
    for(UWidget* Widget:Widgets)if(Widget->GetToolTipText().ToString()==First){Status=Widget;break;}
    if(!TestTrue(TEXT("A genuine dynamic status update supplies the Unicode multiline tooltip"),Status&&Status->GetCachedWidget().IsValid()))return false;
    const auto LiveTooltip=Status->GetCachedWidget()->GetToolTip();
    if(!TestTrue(TEXT("The dynamic status has a real non-interactive tooltip"),LiveTooltip.IsValid()&&!LiveTooltip->IsEmpty()&&!LiveTooltip->IsInteractive()))return false;
    LiveTooltip->OnOpening();
    const FString ArtifactRoot=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Automation/ThemedTooltips")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
    const uint64 StateHash=Session->GetCampaign()->StateHash();
    for(int32 Theme:{0,1})
    {
        Settings->SetInterfaceTheme(Theme);
        TArray<FColor> Pixels;
        if(!TestTrue(TEXT("The actual live tooltip produces a real offscreen PNG"),PaintTooltip(LiveTooltip.ToSharedRef(),ArtifactRoot/FString::Printf(TEXT("theme-%d.png"),Theme),Pixels)))return false;
        const auto Label=TooltipLabel(LiveTooltip->AsWidget());const auto Surface=TooltipSurface(LiveTooltip->AsWidget());
        if(!TestTrue(TEXT("The open tooltip retains its actual themed content"),Label.IsValid()&&Surface.IsValid()))return false;
        TestEqual(TEXT("Unicode and explicit line breaks survive the tooltip path"),Label->GetText().ToString(),Theme==0?First:Updated);
        TestTrue(TEXT("Changing palette updates the already-open tooltip foreground"),Label->GetColorAndOpacity().GetSpecifiedColor().Equals(FPaxUiTheme::Ivory(),.001f));
        TestTrue(TEXT("Changing palette updates the already-open tooltip panel"),Surface->GetBorderImage()->TintColor.GetSpecifiedColor().Equals(FPaxUiTheme::PanelBrush().TintColor.GetSpecifiedColor(),.001f));
        // This non-gamma-corrected offscreen target records the linear panel
        // tint blended over black. Test the theme color, not a saturation cut.
        const FLinearColor Panel = FPaxUiTheme::PanelBrush().TintColor.GetSpecifiedColor();
        const FColor ExpectedPanel = FLinearColor(Panel.R * Panel.A, Panel.G * Panel.A, Panel.B * Panel.A).ToFColor(false);
        int32 GamePanelPixels = 0;
        int32 BrightPixels = 0;
        for (const FColor Pixel : Pixels)
        {
            if (FMath::Abs(int32(Pixel.R) - ExpectedPanel.R) <= 2
                && FMath::Abs(int32(Pixel.G) - ExpectedPanel.G) <= 2
                && FMath::Abs(int32(Pixel.B) - ExpectedPanel.B) <= 2)
            {
                ++GamePanelPixels;
            }
            if (Pixel.R > 220 && Pixel.G > 220 && Pixel.B > 220)
            {
                ++BrightPixels;
            }
        }
        TestTrue(TEXT("Rendered tooltip uses the active panel tint over most of its surface"), GamePanelPixels > Pixels.Num() * 3 / 4);
        TestTrue(TEXT("Rendered tooltip has no large bright editor background"),BrightPixels<Pixels.Num()/4);
        if(Theme==0)
        {
            Shell->SetOrderFeedback(Updated);
            TestEqual(TEXT("Dynamic update preserves public UWidget GetToolTipText"),Status->GetToolTipText().ToString(),Updated);
            TestTrue(TEXT("Dynamic text does not replace the active popup identity"),Status->GetCachedWidget()->GetToolTip()==LiveTooltip);
        }
    }
    TestTrue(TEXT("Theme changes keep the same tooltip popup"),Status->GetCachedWidget()->GetToolTip()==LiveTooltip);
    TestEqual(TEXT("Tooltip styling never mutates the campaign"),Session->GetCampaign()->StateHash(),StateHash);
    TestEqual(TEXT("Tooltip styling does not persist user settings"),Settings->SaveCount,0);
    LiveTooltip->OnClosed();
    Back->ReleaseSlateResources(true);
    const TSharedRef<SWidget> Rebuilt=Back->TakeWidget();
    const auto RebuiltTooltip=Rebuilt->GetToolTip();
    if(!TestTrue(TEXT("UMG rebuild retains the game-owned tooltip"),RebuiltTooltip.IsValid()&&!RebuiltTooltip->IsEmpty()))return false;
    RebuiltTooltip->AsWidget()->SlatePrepass(1.f);
    const auto RebuiltSurface=TooltipSurface(RebuiltTooltip->AsWidget());
    TestTrue(TEXT("Rebuilt tooltip still uses the active game palette"),RebuiltSurface.IsValid()
        &&RebuiltSurface->GetBorderImage()->TintColor.GetSpecifiedColor().Equals(FPaxUiTheme::PanelBrush().TintColor.GetSpecifiedColor(),.001f));
    const auto PlainEditorButton=SNew(SButton).ToolTipText(FText::FromString(TEXT("Unrelated editor tooltip")));
    const auto PlainLabel=TooltipLabel(PlainEditorButton->GetToolTip()->AsWidget());
    TestTrue(TEXT("An unrelated Slate tooltip keeps its stock styling"),PlainLabel.IsValid()
        &&PlainLabel->GetColorAndOpacity().GetSpecifiedColor().Equals(FLinearColor::Black,.001f));
    TestTrue(TEXT("The global editor tooltip brush is untouched"),FCoreStyle::Get().GetBrush(TEXT("ToolTip.BrightBackground"))==EditorBrush
        &&EditorBrush->TintColor==EditorTint);
    AddInfo(TEXT("PAX_THEMED_TOOLTIP_ARTIFACTS ")+ArtifactRoot);
    return true;
}
