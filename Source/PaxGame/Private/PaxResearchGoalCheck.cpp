#include "PaxResearchGoalCheck.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignFlow.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "UnrealClient.h"
#include <vector>

namespace
{
constexpr double OverallTimeoutSeconds = 180.0;
constexpr double StartBudgetSeconds = 20.0;
constexpr double StageTimeoutSeconds = 25.0;
constexpr double ScreenshotTimeoutSeconds = 10.0;
constexpr uint64 MinimumFramesAfterStart = 10;
constexpr float LargeFontMinimum = 20.f;
constexpr double CenterTolerance = 2.0;
constexpr double BannerTopLimit = 160.0;
const TCHAR* GoalKey = TEXT("ind_bergbau_3");
const TCHAR* ExpectedGoalActionLabel = TEXT("Als Forschungsziel setzen");
const TCHAR* NoResearchTitle = TEXT("Keine Forschung aktiv");

const TCHAR* Truth(bool Value) { return Value ? TEXT("true") : TEXT("false"); }

FString EscapeJSON(FString Value)
{
    Value.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
    Value.ReplaceInline(TEXT("\""), TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"), TEXT("\\r"));
    Value.ReplaceInline(TEXT("\n"), TEXT("\\n"));
    Value.ReplaceInline(TEXT("\t"), TEXT("\\t"));
    return Value;
}

FString TechName(int32 TechId)
{
    const auto* Tech = FPaxResearchCatalog::Tech(TechId);
    return Tech ? FString(UTF8_TO_TCHAR(Tech->Name.c_str())) : FString::Printf(TEXT("#%d"), TechId);
}

uint32 AutoPauseMaskOf(const UPaxCampaignSubsystem& Session)
{
    uint32 Mask = 0;
    for (int32 Kind = 0; Kind <= static_cast<int32>(EPaxCampaignEventKind::JumpDetected); ++Kind)
    {
        if (Session.GetAutoPause(Kind)) { Mask |= 1u << Kind; }
    }
    return Mask;
}

bool InVisibleBranch(const UWidget* Widget)
{
    for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
    {
        if (!Branch->IsVisible()) { return false; }
        if (const auto* Switcher = Cast<UWidgetSwitcher>(Branch->GetParent()); Switcher && Switcher->GetActiveWidget() != Branch) { return false; }
    }
    return true;
}

// Converts the cached Slate arrangement into viewport pixels so the checks use
// the real rendered positions of the running game window.
bool WidgetViewportRect(const UWorld& World, UWidget* Widget, FBox2D& OutRect)
{
    if (!Widget || !InVisibleBranch(Widget)) { return false; }
    const FGeometry& Geometry = Widget->GetCachedGeometry();
    const FVector2D Size = Geometry.GetLocalSize();
    if (Size.X < 1. || Size.Y < 1.) { return false; }
    FVector2D MinPixel, MaxPixel, MinLogical, MaxLogical;
    USlateBlueprintLibrary::LocalToViewport(&World, Geometry, FVector2D::ZeroVector, MinPixel, MinLogical);
    USlateBlueprintLibrary::LocalToViewport(&World, Geometry, Size, MaxPixel, MaxLogical);
    OutRect = FBox2D(
        FVector2D(FMath::Min(MinPixel.X, MaxPixel.X), FMath::Min(MinPixel.Y, MaxPixel.Y)),
        FVector2D(FMath::Max(MinPixel.X, MaxPixel.X), FMath::Max(MinPixel.Y, MaxPixel.Y)));
    return OutRect.GetSize().X >= 1. && OutRect.GetSize().Y >= 1.;
}

bool BoxInside(const FBox2D& Inner, const FBox2D& Outer, double Tolerance = 1.0)
{
    return Inner.Min.X >= Outer.Min.X - Tolerance && Inner.Min.Y >= Outer.Min.Y - Tolerance
        && Inner.Max.X <= Outer.Max.X + Tolerance && Inner.Max.Y <= Outer.Max.Y + Tolerance;
}

bool ScreenshotReachable(const FBox2D& Rect, FIntPoint Viewport, double Tolerance = 1.0)
{
    return Rect.Min.X >= -Tolerance && Rect.Min.Y >= -Tolerance
        && Rect.Max.X <= Viewport.X + Tolerance && Rect.Max.Y <= Viewport.Y + Tolerance;
}

UPaxShellActionButton* FindNamedButton(UUserWidget* Root, FName Name, const UWorld& World, FIntPoint Viewport)
{
    auto* Button = Root && Root->WidgetTree ? Cast<UPaxShellActionButton>(Root->WidgetTree->FindWidget(Name)) : nullptr;
    FBox2D Rect;
    return Button && Button->GetIsEnabled() && WidgetViewportRect(World, Button, Rect) && ScreenshotReachable(Rect, Viewport) ? Button : nullptr;
}

UPaxShellActionButton* FindActionButton(UUserWidget* Root, const UWorld& World, FIntPoint Viewport,
    FName Action, int32 Id, bool bRequireOnScreen)
{
    if (!Root || !Root->WidgetTree) { return nullptr; }
    TArray<UWidget*> Widgets;
    Root->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        auto* Button = Cast<UPaxShellActionButton>(Widget);
        FBox2D Rect;
        if (!Button || !Button->GetIsEnabled() || Button->Action != Action || Button->Id != Id) { continue; }
        if (!WidgetViewportRect(World, Button, Rect)) { continue; }
        if (bRequireOnScreen && !ScreenshotReachable(Rect, Viewport)) { continue; }
        return Button;
    }
    return nullptr;
}

UScrollBox* ScrollAncestor(UWidget* Widget)
{
    for (UWidget* Parent = Widget ? Widget->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
    {
        if (auto* Scroll = Cast<UScrollBox>(Parent)) { return Scroll; }
    }
    return nullptr;
}

FString LabelOf(const UPaxShellActionButton* Button)
{
    if (!Button) { return FString(); }
    if (const auto* Label = Cast<UTextBlock>(Button->GetContent())) { return Label->GetText().ToString(); }
    return FString();
}

struct FBannerSnapshot
{
    bool bDisplayed = false;
    bool bCenteredTop = false;
    bool bLargeFont = false;
    bool bInsideNoOverlap = false;
    FString Title;
    FString Meta;
    float FontSize = 0.f;
    FBox2D BannerRect = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
    FBox2D TitleRect = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
    FBox2D MetaRect = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
    bool bArranged = false;
};

FBannerSnapshot ReadBanner(const UWorld& World, UPaxAppShellWidget* Shell, FIntPoint Viewport)
{
    FBannerSnapshot S;
    if (!Shell || !Shell->WidgetTree) { return S; }
    UWidget* Banner = Shell->WidgetTree->FindWidget(TEXT("CurrentResearchBanner"));
    auto* Title = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    if (!Banner || !Title || !Meta) { return S; }
    S.Title = Title->GetText().ToString();
    S.Meta = Meta->GetText().ToString();
    S.FontSize = Title->GetFont().Size;
    S.bDisplayed = InVisibleBranch(Banner) && InVisibleBranch(Title) && InVisibleBranch(Meta);
    S.bArranged = WidgetViewportRect(World, Banner, S.BannerRect)
        && WidgetViewportRect(World, Title, S.TitleRect) && WidgetViewportRect(World, Meta, S.MetaRect);
    if (!S.bArranged) { return S; }
    const FBox2D Screen(FVector2D::ZeroVector, FVector2D(Viewport.X, Viewport.Y));
    const double CenterX = Viewport.X * 0.5;
    S.bCenteredTop = FMath::Abs(S.BannerRect.GetCenter().X - CenterX) <= CenterTolerance
        && FMath::Abs(S.TitleRect.GetCenter().X - CenterX) <= CenterTolerance
        && FMath::Abs(S.MetaRect.GetCenter().X - CenterX) <= CenterTolerance
        && S.BannerRect.Min.Y >= -1. && S.BannerRect.Max.Y <= BannerTopLimit + 1.;
    S.bLargeFont = S.FontSize >= LargeFontMinimum;
    S.bInsideNoOverlap = BoxInside(S.BannerRect, Screen) && BoxInside(S.TitleRect, S.BannerRect)
        && BoxInside(S.MetaRect, S.BannerRect) && BoxInside(S.TitleRect, Screen) && BoxInside(S.MetaRect, Screen)
        && S.MetaRect.Min.Y >= S.TitleRect.Max.Y - 1.;
    return S;
}

FString BoxJSON(const FBox2D& Rect)
{
    return FString::Printf(TEXT("[%.1f,%.1f,%.1f,%.1f]"), Rect.Min.X, Rect.Min.Y, Rect.Max.X, Rect.Max.Y);
}

FString BannerJSON(const FBannerSnapshot& S)
{
    return FString::Printf(TEXT("{\"displayed\":%s,\"arranged\":%s,\"centeredTop\":%s,\"largeFont\":%s,\"insideNoOverlap\":%s,"
        "\"title\":\"%s\",\"meta\":\"%s\",\"fontSize\":%.1f,\"bannerRect\":%s,\"titleRect\":%s,\"metaRect\":%s}"),
        Truth(S.bDisplayed), Truth(S.bArranged), Truth(S.bCenteredTop), Truth(S.bLargeFont), Truth(S.bInsideNoOverlap),
        *EscapeJSON(S.Title), *EscapeJSON(S.Meta), S.FontSize, *BoxJSON(S.BannerRect), *BoxJSON(S.TitleRect), *BoxJSON(S.MetaRect));
}

enum class EStage
{
    WaitTitle, WaitNewGame, WaitStarted, OpenResearch, WaitResearch,
    SelectGoal, WaitGoal, StepShot, AdvanceStep, StepSettle, FinalShot
};

struct FResearchGoalCheck
{
    FString Prefix;
    double Started = 0.0;
    double StageStarted = 0.0;
    double StartClickedAt = 0.0;
    double StartUiSeconds = 0.0;
    EStage Stage = EStage::WaitTitle;
    uint64 WaitFrame = 0;
    uint64 StartFrame = 0;
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<APaxGalaxyPlayerController> Controller;
    TWeakObjectPtr<UPaxAppShellWidget> Shell;
    TWeakObjectPtr<UPaxCampaignSubsystem> Session;
    FIntPoint Viewport = FIntPoint::ZeroValue;
    int32 GoalId = 0;
    FString GoalName;
    std::vector<int32_t> Path;
    int32 StepIndex = 0;
    int32 UiClicks = 0;
    int32 UiClicksAtGoal = 0;
    int32 ScrollAttempts = 0;
    uint64 TotalTicks = 0;
    FString PendingShotPath;
    double PendingShotAt = 0.0;
    TArray<FString> StepRows;
    TArray<FString> TransitionRows;
    FBannerSnapshot IdleBanner;
    bool bFinished = false;
    bool bNoPauseGuard = false;
    bool bFinalPauseSeen = false;
    bool bResumedAfterFinalPause = false;
    bool bPausedBetweenSteps = false;
    bool bResearchAutoPauseActive = false;
    uint32 AutoPauseMaskAtStart = 0;
    uint32 AutoPauseMaskAtEnd = 0;
    FString FinalPauseReason;

    void SetStage(EStage Next, uint64 DelayFrames = 0)
    {
        Stage = Next;
        StageStarted = FPlatformTime::Seconds();
        WaitFrame = GFrameCounter + DelayFrames;
    }

    bool Finish(bool bValid, const FString& Detail)
    {
        if (bFinished) { return false; }
        bFinished = true;
        const double Now = FPlatformTime::Seconds();
        FString PathIds;
        for (size_t Index = 0; Index < Path.size(); ++Index)
        {
            if (Index) { PathIds += TEXT(","); }
            PathIds += FString::FromInt(Path[Index]);
        }
#if UE_BUILD_SHIPPING
        constexpr bool bShipping = true;
#else
        constexpr bool bShipping = false;
#endif
        const FString Json = FString::Printf(
            TEXT("{\n\"schema\":1,\n\"kind\":\"PaxResearchGoalCheck\",\n\"valid\":%s,\n\"detail\":\"%s\",\n"
                 "\"shipping\":%s,\n\"buildConfiguration\":\"%s\",\n\"requiresCookedData\":%s,\n\"executable\":\"%s\",\n"
                 "\"scriptedUiClicks\":true,\n\"uiClicks\":%d,\n\"uiClicksAtGoalSelection\":%d,\n\"clicksAfterGoalSelection\":%d,\n"
                 "\"viewport\":[%d,%d],\n\"startUiSeconds\":%.3f,\n\"totalWallSeconds\":%.3f,\n\"framesRendered\":%llu,\n"
                 "\"goal\":{\"id\":%d,\"key\":\"%s\",\"name\":\"%s\",\"path\":[%s]},\n"
                 "\"idleBannerBeforeGoal\":%s,\n\"totalTicks\":%llu,\n\"simulatedSeconds\":%.1f,\n"
                 "\"autoPause\":{\"maskAtStart\":%u,\"maskAtEnd\":%u,\"researchCompletionEnabled\":%s,"
                 "\"pausedBetweenSteps\":%s,\"finalPauseTriggered\":%s,"
                 "\"finalPauseReason\":\"%s\",\"resumedAfterFinalPause\":%s},\n"
                 "\"steps\":[%s],\n\"transitions\":[%s]\n}\n"),
            Truth(bValid), *EscapeJSON(Detail), Truth(bShipping), *EscapeJSON(LexToString(FApp::GetBuildConfiguration())),
            Truth(FPlatformProperties::RequiresCookedData()), *EscapeJSON(FPlatformProcess::ExecutablePath()),
            UiClicks, UiClicksAtGoal, UiClicks - UiClicksAtGoal, Viewport.X, Viewport.Y, StartUiSeconds,
            Now - Started, static_cast<unsigned long long>(GFrameCounter - StartFrame),
            GoalId, *EscapeJSON(FString(GoalKey)), *EscapeJSON(GoalName), *PathIds,
            *BannerJSON(IdleBanner), static_cast<unsigned long long>(TotalTicks), TotalTicks * FPaxCampaign::TickSeconds,
            AutoPauseMaskAtStart, AutoPauseMaskAtEnd, Truth(bResearchAutoPauseActive), Truth(bPausedBetweenSteps),
            Truth(bFinalPauseSeen), *EscapeJSON(FinalPauseReason), Truth(bResumedAfterFinalPause),
            *FString::Join(StepRows, TEXT(",")), *FString::Join(TransitionRows, TEXT(",")));
        const FString Temp = Prefix + TEXT(".json.pending");
        const FString Final = Prefix + TEXT(".json");
        const bool bSaved = FFileHelper::SaveStringToFile(Json, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            && IFileManager::Get().Move(*Final, *Temp, false, true);
        UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck %s"), *Json.TrimEnd());
        if (!bSaved) { UE_LOG(LogTemp, Error, TEXT("PaxResearchGoalCheck could not write %s"), *Final); }
        FPlatformMisc::RequestExitWithStatus(false, (bValid && bSaved) ? 0 : 2);
        return false;
    }

    void RequestScreenshot(const FString& ShotPath)
    {
        PendingShotPath = ShotPath;
        PendingShotAt = FPlatformTime::Seconds();
        FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
    }

    bool NextStepBanner(FBannerSnapshot& Snapshot, FString& Error)
    {
        const auto* Domain = Session->GetCampaign();
        const int32 Player = Session->GetPlayerEmpireId();
        auto* Empire = Domain ? Domain->FindEmpire(Player) : nullptr;
        if (!Empire) { Error = TEXT("Campaign empire disappeared"); return false; }
        const int32 Active = Empire->ResearchTechId;
        const int32 Expected = Path[StepIndex];
        if (Active != Expected)
        {
            Error = FString::Printf(TEXT("Expected automatic active project %d (%s), found %d"), Expected, *TechName(Expected), Active);
            return false;
        }
        Snapshot = ReadBanner(*World, Shell.Get(), Viewport);
        if (!Snapshot.bDisplayed || !Snapshot.bArranged)
        {
            Error = FString::Printf(TEXT("Top-center banner is not displayed for %s"), *TechName(Active));
            return false;
        }
        if (!Snapshot.Title.Contains(TechName(Active)))
        {
            Error = FString::Printf(TEXT("Banner title '%s' does not name active research '%s'"), *Snapshot.Title, *TechName(Active));
            return false;
        }
        if (!Snapshot.Meta.Contains(TEXT("Ziel:")) || !Snapshot.Meta.Contains(GoalName))
        {
            Error = FString::Printf(TEXT("Banner meta '%s' does not name the stored goal '%s'"), *Snapshot.Meta, *GoalName);
            return false;
        }
        if (!Snapshot.bCenteredTop || !Snapshot.bInsideNoOverlap)
        {
            Error = FString::Printf(TEXT("Banner is not large at the top center: banner=%s title=%s meta=%s viewport=%dx%d"),
                *BoxJSON(Snapshot.BannerRect), *BoxJSON(Snapshot.TitleRect), *BoxJSON(Snapshot.MetaRect), Viewport.X, Viewport.Y);
            return false;
        }
        if (!Snapshot.bLargeFont)
        {
            Error = FString::Printf(TEXT("Banner font %.1f is smaller than %.0f"), Snapshot.FontSize, LargeFontMinimum);
            return false;
        }
        return true;
    }

    bool Tick(float)
    {
        if (bFinished) { return false; }
        const double Now = FPlatformTime::Seconds();
        if (Started == 0.0) { Started = Now; }
        if (Now - Started > OverallTimeoutSeconds)
        {
            return Finish(false, TEXT("Timed out waiting for the real in-game research goal flow"));
        }
        if (bNoPauseGuard && Session.IsValid() && Session->HasActiveGame() && Session->IsPaused())
        {
            bPausedBetweenSteps = true;
            return Finish(false, FString::Printf(TEXT("The game paused between research steps at stage %d (reason '%s')"),
                static_cast<int32>(Stage), *Session->GetPauseReason()));
        }
        if (!PendingShotPath.IsEmpty())
        {
            if (!FScreenshotRequest::IsScreenshotRequested() && IFileManager::Get().FileSize(*PendingShotPath) > 0)
            {
                UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck screenshot saved %s"), *PendingShotPath);
                PendingShotPath.Empty();
                WaitFrame = GFrameCounter + 3;
            }
            else if (Now - PendingShotAt > ScreenshotTimeoutSeconds)
            {
                return Finish(false, FString::Printf(TEXT("Screenshot %s did not finish"), *PendingShotPath));
            }
            else
            {
                return true;
            }
        }
        if (!World.IsValid() || !Shell.IsValid() || !Session.IsValid() || !Controller.IsValid())
        {
            UWorld* FoundWorld = nullptr;
            if (GEngine)
            {
                for (const FWorldContext& Context : GEngine->GetWorldContexts())
                {
                    if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->HasBegunPlay())
                    {
                        FoundWorld = Context.World();
                        break;
                    }
                }
            }
            if (!FoundWorld || !FoundWorld->GetGameViewport() || !FoundWorld->GetGameViewport()->Viewport) { return true; }
            auto* PC = Cast<APaxGalaxyPlayerController>(FoundWorld->GetFirstPlayerController());
            auto* FoundShell = PC ? PC->GetAppShell() : nullptr;
            auto* FoundSession = FoundWorld->GetGameInstance()
                ? FoundWorld->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>() : nullptr;
            const FIntPoint Size = FoundWorld->GetGameViewport()->Viewport->GetSizeXY();
            if (!PC || !PC->GetLocalPlayer() || !FoundShell || !FoundSession || Size.X < 800 || Size.Y < 600) { return true; }
            if (FoundWorld->GetNetMode() != NM_Standalone || !PaxCampaignFlow::IsEnabled(FoundWorld))
            {
                return Finish(false, TEXT("Requires the normal standalone campaign mode"));
            }
            World = FoundWorld; Controller = PC; Shell = FoundShell; Session = FoundSession; Viewport = Size;
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck world ready viewport=%dx%d"), Size.X, Size.Y);
        }
        if (Stage != EStage::WaitTitle && GFrameCounter < WaitFrame) { return true; }
        if (Stage != EStage::WaitTitle && Now - StageStarted > StageTimeoutSeconds)
        {
            return Finish(false, FString::Printf(TEXT("Stage %d timed out waiting for a real UI state"), static_cast<int32>(Stage)));
        }
        UPaxAppShellWidget* ShellPtr = Shell.Get();
        const auto* Domain = Session->GetCampaign();

        switch (Stage)
        {
        case EStage::WaitTitle:
        {
            if (!ShellPtr->IsInViewport() || ShellPtr->IsStudioIntroActive() || ShellPtr->GetScreen() != EPaxAppScreen::Title) { return true; }
            auto* NewGame = FindNamedButton(ShellPtr, TEXT("TitleNew"), *World, Viewport);
            if (!NewGame) { return true; }
            FBox2D Rect;
            WidgetViewportRect(*World, NewGame, Rect);
            StartFrame = GFrameCounter;
            ++UiClicks;
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck REAL_TITLE viewport=%dx%d frames=%llu click TitleNew rect=%s"),
                Viewport.X, Viewport.Y, static_cast<unsigned long long>(StartFrame), *BoxJSON(Rect));
            NewGame->OnClicked.Broadcast();
            SetStage(EStage::WaitNewGame, 2);
            return true;
        }
        case EStage::WaitNewGame:
        {
            if (ShellPtr->GetScreen() != EPaxAppScreen::NewGame) { return true; }
            auto* Start = FindNamedButton(ShellPtr, TEXT("StartCampaign"), *World, Viewport);
            if (!Start) { return true; }
            FBox2D Rect;
            WidgetViewportRect(*World, Start, Rect);
            StartClickedAt = Now;
            ++UiClicks;
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck click StartCampaign rect=%s"), *BoxJSON(Rect));
            Start->OnClicked.Broadcast();
            SetStage(EStage::WaitStarted, 2);
            return true;
        }
        case EStage::WaitStarted:
        {
            if (!Session->HasActiveGame() || ShellPtr->GetScreen() != EPaxAppScreen::Galaxy || !ShellPtr->IsInViewport()) { return true; }
            StartUiSeconds = Now - StartClickedAt;
            if (!FMath::IsFinite(StartUiSeconds) || StartUiSeconds < 0. || StartUiSeconds > StartBudgetSeconds)
            {
                return Finish(false, FString::Printf(TEXT("New game start took %.2f s (budget %.1f s)"), StartUiSeconds, StartBudgetSeconds));
            }
            if (!Domain || !Domain->GetState().Setup.bExpandedCatalog)
            {
                return Finish(false, TEXT("Started campaign did not use the expanded research catalog"));
            }
            // Keep the shipped auto-pause settings untouched. The goal chain must
            // advance without pausing the campaign between research steps.
            Session->SetEmpireAIForTesting(Session->GetPlayerEmpireId() == 0 ? 1 : 0, false);
            AutoPauseMaskAtStart = AutoPauseMaskOf(*Session);
            bResearchAutoPauseActive = Session->GetAutoPause(static_cast<int32>(EPaxCampaignEventKind::ResearchCompleted));
            if (!bResearchAutoPauseActive)
            {
                return Finish(false, FString::Printf(TEXT("Automatic pause for completed research is not active in the shipped settings (mask %u)"), AutoPauseMaskAtStart));
            }
            Session->AcknowledgeEventPause();
            if (Session->IsPaused()) { return Finish(false, TEXT("Campaign stayed paused after the real start")); }
            bNoPauseGuard = true;
            const auto* Goal = FPaxResearchCatalog::TechByKey(TCHAR_TO_UTF8(GoalKey));
            if (!Goal) { return Finish(false, FString::Printf(TEXT("Goal %s is missing from the shipped catalog"), GoalKey)); }
            GoalId = Goal->Id;
            GoalName = TechName(GoalId);
            const int32 Player = Session->GetPlayerEmpireId();
            if (Domain->HasTech(Player, GoalId)) { return Finish(false, TEXT("The chosen goal was already researched")); }
            if (Domain->CanResearch(Player, GoalId).Ok()) { return Finish(false, TEXT("The chosen goal has no missing prerequisites")); }
            Path = Domain->GetResearchGoalPath(Player, GoalId);
            if (Path.size() < 3 || Path.back() != GoalId)
            {
                return Finish(false, FString::Printf(TEXT("Goal path has %d steps and does not end at the target"), static_cast<int32>(Path.size())));
            }
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck STARTED startUi=%.3fs goal=%d '%s' steps=%d first=%d '%s' autoPauseMask=%u"),
                StartUiSeconds, GoalId, *GoalName, static_cast<int32>(Path.size()), Path.front(), *TechName(Path.front()), AutoPauseMaskAtStart);
            SetStage(EStage::OpenResearch, 4);
            return true;
        }
        case EStage::OpenResearch:
        {
            // The large top-center research banner is an actual button. Click it
            // in the running game to prove that it routes to the research page.
            auto* Banner = FindNamedButton(ShellPtr, TEXT("CurrentResearchBanner"), *World, Viewport);
            if (!Banner) { return true; }
            FBox2D Rect;
            WidgetViewportRect(*World, Banner, Rect);
            ++UiClicks;
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck click CurrentResearchBanner rect=%s action=%s id=%d"),
                *BoxJSON(Rect), *Banner->Action.ToString(), Banner->Id);
            Banner->OnClicked.Broadcast();
            SetStage(EStage::WaitResearch, 3);
            return true;
        }
        case EStage::WaitResearch:
        {
            if (ShellPtr->GetScreen() != EPaxAppScreen::Research) { return true; }
            auto* Graph = Cast<UPaxResearchGraphWidget>(ShellPtr->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
            if (!Graph || !InVisibleBranch(Graph) || Graph->GetCachedGeometry().GetLocalSize().X < 2.) { return true; }
            IdleBanner = ReadBanner(*World, ShellPtr, Viewport);
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck RESEARCH_SCREEN idleTitle='%s' idleDisplayed=%s"),
                *IdleBanner.Title, Truth(IdleBanner.bDisplayed && IdleBanner.Title.Contains(NoResearchTitle)));
            Graph->OnProjectSelected.Execute(GoalId);
            SetStage(EStage::SelectGoal, 3);
            return true;
        }
        case EStage::SelectGoal:
        {
            auto* GoalButton = FindActionButton(ShellPtr, *World, Viewport, TEXT("ResearchGoal"), GoalId, false);
            if (!GoalButton) { return true; }
            FBox2D ButtonRect, ScrollRect;
            if (!WidgetViewportRect(*World, GoalButton, ButtonRect)) { return true; }
            if (!ScreenshotReachable(ButtonRect, Viewport))
            {
                auto* Scroll = ScrollAncestor(GoalButton);
                if (!Scroll || !WidgetViewportRect(*World, Scroll, ScrollRect))
                {
                    return Finish(false, TEXT("The goal action is outside the viewport and has no scrollable inspector"));
                }
                if (++ScrollAttempts > 3)
                {
                    return Finish(false, FString::Printf(TEXT("The goal action stayed outside the viewport after scrolling: button=%s scroll=%s"),
                        *BoxJSON(ButtonRect), *BoxJSON(ScrollRect)));
                }
                const double Current = Scroll->GetScrollOffset();
                const double Max = Scroll->GetScrollOffsetOfEnd();
                const double Top = ButtonRect.Min.Y - ScrollRect.Min.Y + Current;
                const double Bottom = ButtonRect.Max.Y - ScrollRect.Min.Y + Current;
                const double ViewHeight = ScrollRect.GetSize().Y;
                double Target = Current;
                if (Bottom > ViewHeight) { Target = Bottom - ViewHeight + 4.; }
                else if (Top < 0.) { Target = Top - 4.; }
                Target = FMath::Clamp(Target, 0., Max);
                UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck scroll inspector offset %.1f -> %.1f (max %.1f) button=%s scroll=%s"),
                    Current, Target, Max, *BoxJSON(ButtonRect), *BoxJSON(ScrollRect));
                Scroll->SetScrollOffset(Target);
                WaitFrame = GFrameCounter + 3;
                return true;
            }
            const FString Label = LabelOf(GoalButton);
            if (Label != ExpectedGoalActionLabel)
            {
                return Finish(false, FString::Printf(TEXT("Unexpected goal action label '%s'"), *Label));
            }
            ++UiClicks;
            UiClicksAtGoal = UiClicks;
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck click ResearchGoal id=%d label='%s' rect=%s"), GoalId, *Label, *BoxJSON(ButtonRect));
            GoalButton->OnClicked.Broadcast();
            SetStage(EStage::WaitGoal, 2);
            return true;
        }
        case EStage::WaitGoal:
        {
            const int32 Player = Session->GetPlayerEmpireId();
            const auto* Empire = Domain ? Domain->FindEmpire(Player) : nullptr;
            if (!Empire) { return Finish(false, TEXT("Campaign empire disappeared after goal selection")); }
            if (Empire->ResearchGoalTechId != GoalId)
            {
                return Finish(false, FString::Printf(TEXT("Goal selection did not store goal %d (stored %d, last error '%s')"),
                    GoalId, Empire->ResearchGoalTechId, *Session->GetLastError()));
            }
            if (Empire->ResearchTechId != Path.front())
            {
                return Finish(false, FString::Printf(TEXT("Goal selection did not start first step %d (active %d)"),
                    Path.front(), Empire->ResearchTechId));
            }
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck GOAL_SET id=%d path=%d storedGoal=%d active=%d '%s'"),
                GoalId, static_cast<int32>(Path.size()), Empire->ResearchGoalTechId, Empire->ResearchTechId, *TechName(Empire->ResearchTechId));
            StepIndex = 0;
            SetStage(EStage::StepShot, 3);
            return true;
        }
        case EStage::StepShot:
        {
            FBannerSnapshot Snapshot;
            FString Error;
            if (!NextStepBanner(Snapshot, Error)) { return Finish(false, Error); }
            const int32 TechId = Path[StepIndex];
            const FString ShotPath = FString::Printf(TEXT("%s-step%d.png"), *Prefix, StepIndex + 1);
            StepRows.Add(FString::Printf(
                TEXT("{\"index\":%d,\"techId\":%d,\"name\":\"%s\",\"paused\":false,\"banner\":%s,\"screenshot\":\"%s\"}"),
                StepIndex + 1, TechId, *EscapeJSON(TechName(TechId)), *BannerJSON(Snapshot), *EscapeJSON(FPaths::GetCleanFilename(ShotPath))));
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck STEP %d/%d active=%d '%s' title='%s' meta='%s' font=%.0f banner=%s titleRect=%s"),
                StepIndex + 1, static_cast<int32>(Path.size()), TechId, *TechName(TechId), *Snapshot.Title, *Snapshot.Meta,
                Snapshot.FontSize, *BoxJSON(Snapshot.BannerRect), *BoxJSON(Snapshot.TitleRect));
            RequestScreenshot(ShotPath);
            SetStage(EStage::AdvanceStep);
            return true;
        }
        case EStage::AdvanceStep:
        {
            const int32 Player = Session->GetPlayerEmpireId();
            const int32 Active = Path[StepIndex];
            const int64 Eta = Domain->GetResearchEtaTicks(Player);
            if (Eta <= 0) { return Finish(false, FString::Printf(TEXT("Active project %d has no finite remaining duration"), Active)); }
            // The final completion legitimately pauses on the active research
            // auto-pause; every earlier step must never pause the game.
            const bool bFinalStep = StepIndex + 1 == static_cast<int32>(Path.size());
            if (bFinalStep) { bNoPauseGuard = false; }
            const uint64 BeforeTick = Domain->GetState().Tick;
            Session->AdvanceForTesting((Eta + 1) * FPaxCampaign::TickSeconds);
            for (int32 Guard = 0; Guard < 64 && !Domain->HasTech(Player, Active); ++Guard)
            {
                Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
            }
            TotalTicks += Domain->GetState().Tick - BeforeTick;
            if (!Domain->HasTech(Player, Active))
            {
                return Finish(false, FString::Printf(TEXT("Project %d did not complete through the real campaign clock"), Active));
            }
            SetStage(EStage::StepSettle, 2);
            return true;
        }
        case EStage::StepSettle:
        {
            const int32 Player = Session->GetPlayerEmpireId();
            const auto* Empire = Domain->FindEmpire(Player);
            if (!Empire) { return Finish(false, TEXT("Campaign empire disappeared after a step")); }
            const int32 Completed = Path[StepIndex];
            if (!Domain->HasTech(Player, Completed)) { return Finish(false, TEXT("Completed project vanished")); }
            if (StepIndex + 1 >= static_cast<int32>(Path.size()) && !bFinalPauseSeen)
            {
                // Auto-pause is still active. The target completion is a genuine
                // research completion without a stored goal, so it must pause.
                if (!Session->IsPaused())
                {
                    return Finish(false, TEXT("Automatic pause did not trigger after the final research step"));
                }
                bFinalPauseSeen = true;
                FinalPauseReason = Session->GetPauseReason();
                Session->AcknowledgeEventPause();
                if (Session->IsPaused())
                {
                    return Finish(false, FString::Printf(TEXT("The game stayed paused after acknowledging the final research pause: %s"), *Session->GetPauseReason()));
                }
                bResumedAfterFinalPause = true;
                WaitFrame = GFrameCounter + 2;
                return true;
            }
            const FBannerSnapshot Snapshot = ReadBanner(*World, ShellPtr, Viewport);
            if (StepIndex + 1 < static_cast<int32>(Path.size()))
            {
                const int32 Next = Path[StepIndex + 1];
                if (Empire->ResearchTechId != Next)
                {
                    return Finish(false, FString::Printf(TEXT("Next goal step %d (%s) did not start automatically; active %d"),
                        Next, *TechName(Next), Empire->ResearchTechId));
                }
                if (Empire->ResearchGoalTechId != GoalId)
                {
                    return Finish(false, TEXT("Stored research goal was cleared before the target completed"));
                }
                if (!Snapshot.bDisplayed || !Snapshot.Title.Contains(TechName(Next)))
                {
                    return Finish(false, FString::Printf(TEXT("Top-center banner did not update automatically from %s to %s (title '%s')"),
                        *TechName(Completed), *TechName(Next), *Snapshot.Title));
                }
                if (!Snapshot.bCenteredTop || !Snapshot.bLargeFont || !Snapshot.bInsideNoOverlap
                    || !Snapshot.Meta.Contains(TEXT("Ziel:")) || !Snapshot.Meta.Contains(GoalName))
                {
                    return Finish(false, FString::Printf(TEXT("Banner lost its goal layout after %s -> %s: %s"),
                        *TechName(Completed), *TechName(Next), *BannerJSON(Snapshot)));
                }
                TransitionRows.Add(FString::Printf(
                    TEXT("{\"completedTechId\":%d,\"completed\":\"%s\",\"nextTechId\":%d,\"next\":\"%s\",\"automaticStart\":true,\"clicksAfterGoalSelection\":%d,\"autoPauseActive\":true,\"pausedAfterCompletion\":false,\"pauseReason\":\"\",\"banner\":%s}"),
                    Completed, *EscapeJSON(TechName(Completed)), Next, *EscapeJSON(TechName(Next)), UiClicks - UiClicksAtGoal, *BannerJSON(Snapshot)));
                UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck SWITCH %d/%d %s -> %s automatic=True clicks=%d title='%s'"),
                    StepIndex + 1, static_cast<int32>(Path.size()), *TechName(Completed), *TechName(Next), UiClicks - UiClicksAtGoal, *Snapshot.Title);
                ++StepIndex;
                SetStage(EStage::StepShot, 2);
                return true;
            }
            if (Empire->ResearchGoalTechId != 0 || Empire->ResearchTechId != 0)
            {
                return Finish(false, FString::Printf(TEXT("Target completion left goal=%d active=%d"), Empire->ResearchGoalTechId, Empire->ResearchTechId));
            }
            if (!Snapshot.bDisplayed || !Snapshot.Title.Contains(NoResearchTitle) || Snapshot.Meta.Contains(TEXT("Ziel:")))
            {
                return Finish(false, FString::Printf(TEXT("Final banner did not report idle research (title '%s' meta '%s')"), *Snapshot.Title, *Snapshot.Meta));
            }
            if (!Snapshot.bCenteredTop || !Snapshot.bLargeFont || !Snapshot.bInsideNoOverlap)
            {
                return Finish(false, FString::Printf(TEXT("Final idle banner lost its top-center layout: %s"), *BannerJSON(Snapshot)));
            }
            TransitionRows.Add(FString::Printf(
                TEXT("{\"completedTechId\":%d,\"completed\":\"%s\",\"nextTechId\":0,\"next\":\"\",\"automaticStart\":false,\"goalCleared\":true,\"clicksAfterGoalSelection\":%d,\"autoPauseActive\":true,\"pausedAfterCompletion\":true,\"pauseReason\":\"%s\",\"resumedAfterAcknowledge\":%s,\"banner\":%s}"),
                Completed, *EscapeJSON(TechName(Completed)), UiClicks - UiClicksAtGoal, *EscapeJSON(FinalPauseReason), Truth(bResumedAfterFinalPause), *BannerJSON(Snapshot)));
            UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck TARGET_DONE %s -> idle title='%s' meta='%s' totalTicks=%llu clicksAfterGoal=%d"),
                *TechName(Completed), *Snapshot.Title, *Snapshot.Meta, static_cast<unsigned long long>(TotalTicks), UiClicks - UiClicksAtGoal);
            RequestScreenshot(Prefix + TEXT("-final.png"));
            SetStage(EStage::FinalShot, 2);
            return true;
        }
        case EStage::FinalShot:
        {
            const uint64 Frames = GFrameCounter - StartFrame;
            const int32 ClicksAfterGoal = UiClicks - UiClicksAtGoal;
            if (Frames < MinimumFramesAfterStart || ClicksAfterGoal != 0)
            {
                return Finish(false, FString::Printf(TEXT("Responsiveness or click contract failed: frames=%llu clicksAfterGoal=%d"),
                    static_cast<unsigned long long>(Frames), ClicksAfterGoal));
            }
            AutoPauseMaskAtEnd = AutoPauseMaskOf(*Session);
            if (bPausedBetweenSteps || !bFinalPauseSeen || !bResumedAfterFinalPause
                || AutoPauseMaskAtEnd != AutoPauseMaskAtStart)
            {
                return Finish(false, TEXT("Automatic pause audit failed: the settings changed or the pause checks did not stay consistent"));
            }
            if (Session->IsPaused())
            {
                return Finish(false, FString::Printf(TEXT("The game paused again after the final research pause was acknowledged: %s"),
                    *Session->GetPauseReason()));
            }
            return Finish(true, FString::Printf(
                TEXT("Built game started in %.2f s and completed %d research steps in %.1f simulated s with %d UI clicks after goal selection; automatic pause stayed active (mask %u) and never paused the game between steps; the final completion paused as configured ('%s') and resumed after acknowledgement"),
                StartUiSeconds, static_cast<int32>(Path.size()), TotalTicks * FPaxCampaign::TickSeconds, ClicksAfterGoal,
                AutoPauseMaskAtStart, *FinalPauseReason));
        }
        }
        return true;
    }
};

TUniquePtr<FResearchGoalCheck> Check;
FTSTicker::FDelegateHandle Handle;
}

bool StartPaxResearchGoalCheck()
{
    FString Prefix;
    if (!FParse::Value(FCommandLine::Get(), TEXT("PaxResearchGoalCheck="), Prefix)) { return false; }
    if (Handle.IsValid()) { return true; }
    Prefix = Prefix.TrimQuotes();
    FPaths::NormalizeFilename(Prefix);
    if (Prefix.IsEmpty() || FPaths::IsRelative(Prefix) || Prefix.Contains(TEXT("\n")) || Prefix.Contains(TEXT("\r"))
        || !FPaths::CollapseRelativeDirectories(Prefix) || FPaths::IsRelative(Prefix) || FPaths::GetCleanFilename(Prefix).IsEmpty())
    {
        UE_LOG(LogTemp, Error, TEXT("PaxResearchGoalCheck needs an absolute output prefix"));
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return true;
    }
    for (const TCHAR* Extension : {TEXT(".json"), TEXT(".json.pending"), TEXT("-final.png")})
    {
        if (IFileManager::Get().FileExists(*(Prefix + Extension)))
        {
            UE_LOG(LogTemp, Error, TEXT("PaxResearchGoalCheck refuses an existing output prefix: %s"), *Prefix);
            FPlatformMisc::RequestExitWithStatus(false, 2);
            return true;
        }
    }
    if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Prefix), true))
    {
        UE_LOG(LogTemp, Error, TEXT("PaxResearchGoalCheck cannot create the evidence directory"));
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return true;
    }
    Check = MakeUnique<FResearchGoalCheck>();
    Check->Prefix = Prefix;
    UE_LOG(LogTemp, Display, TEXT("PaxResearchGoalCheck waiting output=%s"), *Prefix);
    Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Check.Get(), &FResearchGoalCheck::Tick));
    return true;
}

void StopPaxResearchGoalCheck()
{
    if (Handle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Handle); }
    Handle.Reset();
    Check.Reset();
}
