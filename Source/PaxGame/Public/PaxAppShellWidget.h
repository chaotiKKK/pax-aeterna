#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxUiMotion.h"
#include "PaxHaptics.h"
#include "PaxInputBuffer.h"
#include "PaxFocusOverlay.h"

class UPaxShellActionButton;
#include "Types/SlateEnums.h"
#include "FPaxCampaign.h"
#include "PaxQuickJump.h"
#include "PaxResearchViewModel.h"
#include "PaxAppShellWidget.generated.h"

class UOverlay;

enum class EPaxTacticClashResult : uint8;
enum class EPaxReportInteraction : uint8;
enum class EPaxUiTone : uint8;

class UPaxCampaignSubsystem;
class UPaxShellActionButton;
class UVerticalBox;
class UHorizontalBox;
class UWidgetSwitcher;
class UTextBlock;
class UEditableTextBox;
class UComboBoxString;
class UImage;
class UTextureRenderTarget2D;
class UScrollBox;
class UBorder;
class UButton;
class APaxGalaxyMapActor;
class UPaxOrbitCameraComponent;
class APaxCampaignVisualsActor;
class APaxHoloTableActor;
class UPaxHoloSystemWidget;
class UPaxHullPanel;
class UPaxScrollFadeOverlay;
class UPaxNativeCueBinder;
class UScrollBox;
class SWidget;
class UPaxResearchGraphWidget;
class UProgressBar;
class USizeBox;
class UWrapBox;
class UProgressBar;
enum class EPaxUiMetric : uint8;
enum class EPaxUiGlyph : uint8;
class UPaxUiGlyph;
class UPaxUpdateSubsystem;

UENUM(BlueprintType)
enum class EPaxAppScreen : uint8
{
    Title, NewGame, Save, Load, Multiplayer, Options,
    Galaxy, Planet, Research, Shipyard, Fleet, Battle, Empire
};

DECLARE_MULTICAST_DELEGATE_OneParam(FPaxAppScreenChanged, EPaxAppScreen);
DECLARE_MULTICAST_DELEGATE(FPaxDraftDesignChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FPaxPreviewInteraction, float, float);
DECLARE_MULTICAST_DELEGATE_OneParam(FPaxInspectorShipSelection, int32);
DECLARE_MULTICAST_DELEGATE_TwoParams(FPaxFleetGroupRequest, int32, bool);
DECLARE_MULTICAST_DELEGATE_OneParam(FPaxSystemFocusRequest,int32);

/** One local-player shell. Commands and availability always come from Campaign. */
UCLASS()
class PAXGAME_API UPaxAppShellWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
    virtual void NativeDestruct() override;
    UFUNCTION() void EnsureBuilt();
    void BindCampaign(UPaxCampaignSubsystem* InCampaign);
    UPaxCampaignSubsystem* GetCampaignSession() const { return Campaign; }
    void Refresh();
    void ShowScreen(EPaxAppScreen Screen);
    void OpenPlanet(int32 SystemId, int32 PlanetId);
    void ShowPlanet(int32 PlanetId);
    void RememberWorkspaceLocation();
    void SelectSystem(int32 SystemId);
    void SelectShip(int32 ShipId);
    void SetSelectedShipContext(int32 ShipId);
    void SetFleetSelection(const TArray<int32>& ShipIds);
    /** Hovered jump target for the current fleet selection; 0 clears the preview. */
    void SetJumpPreviewTarget(int32 SystemId);
    void RefreshJumpPreview();
    void RefreshFleetRoutePanel() { RefreshRoutePanel(); }
    int32 GetJumpPreviewTargetForTesting() const { return JumpPreviewTarget; }
    const FString& GetJumpPreviewShortForTesting() const { return JumpPreviewShort; }
    const FString& GetJumpPreviewDetailsForTesting() const { return JumpPreviewDetails; }
    void SetSelectedFleetNumber(int32 Number);
    int32 GetSelectedFleetNumber() const { return SelectedFleetNumber; }
    EPaxAppScreen GetScreen() const { return CurrentScreen; }
    /** Share of the viewport covered by the live battle's right-hand orders panel. */
    float GetBattleViewportRightInsetFraction() const;
    /** Share of the viewport covered by the full-height navigation rail. */
    float GetBattleViewportLeftInsetFraction() const;
    int32 GetSelectedSystemId() const { return SelectedSystemId; }
    int32 GetSelectedPlanetId() const { return SelectedPlanetId; }
    int32 GetSelectedShipId() const { return SelectedShipId; }
    // Live text of the galaxy inspector title for capture evidence (empty when no ship is shown).
    FString GetShipInspectorTitleText() const;
    int32 GetSelectedBattleId() const { return SelectedBattleId; }
    bool IsHelpOpen() const { return bHelpOpen; }
    /** Opens or closes the contextual help overlay (F1, footer "?" and capture fixture). */
    void ToggleHelp();
    // Presentation-only evidence for the real after-action-report interaction path.
    int32 GetReportAudioTriggerCountForTesting() const { return ReportAudioTriggerCount; }
    FString GetLastReportAudioCueForTesting() const { return LastReportAudioCue; }
    bool AllowsMapInput() const;
    /** Actual visible map chrome in absolute Slate coordinates, after layout. */
    void CollectMapHudBounds(TArray<FBox2D>& OutBounds) const;
    bool AllowsOrderInput() const;
    bool DismissCampaignOutcomeIfOpen();
    void ToggleCampaignPause();
    bool IsFrontEndPresentationActive() const;
    void SetTitleSceneVisible(bool bVisible);
    bool IsStudioIntroActive() const;
    /**
     * Enables the optional frontier scenario through the visible new-game
     * toggle. Returns false when that control is unavailable. bOutChanged is
     * true when the click rebuilt the page and the caller must retry next frame.
     */
    bool EnsureFrontierScenarioEnabled(bool& bOutChanged, FString& OutError);
    /** Pins the decision-event rule profile before a replay starts through the New Game page. */
    void SetDecisionEventsVersionForReplay(int32 Version);
    bool IsStudioIntroVisible() const { return IsStudioIntroActive(); }
    bool IsNativeFocusFrameVisibleForTesting() const { return FocusOverlay && FocusOverlay->HasTarget(); }
    FVector2D GetNativeFocusFrameSizeForTesting() const { return FocusOverlay ? FocusOverlay->GetTargetSize() : FVector2D::ZeroVector; }
    int32 GetNativeCueCountForTesting() const { return NativeCueCount; }
    void ResetNativeCueCountForTesting() { NativeCueCount = 0; }
    void SetCueClockForTesting(double Seconds) { CueClock = Seconds; }
    /**
     * Real user press gate. Returns true when the press was held for later and the
     * caller must not run it; false means the caller runs it now.
     */
    bool BufferUserPress(UPaxShellActionButton* Button);
    /** Blocks real presses for a confirmation surface or a blocking transition. */
    void BlockUserInputFor(float Seconds);
    int32 GetUserPressCountForTesting() const { return UserPressCount; }
    int32 GetBufferedPressCountForTesting() const { return BufferedPressCount; }
    int32 GetExecutedBufferedPressCountForTesting() const { return ExecutedPressCount; }
    /** Scrolls Row into the one interactive section scroll with a margin. */
    void RevealFocusedRow(UWidget* Row);
    /** Wires explicit deck-boundary wrap for the current menu page. */
    void ConfigureMenuNavigation();
    int32 GetFocusRevealCountForTesting() const { return FocusRevealCount; }
    TArray<UPaxShellActionButton*> GetMenuNavigationRowsForTesting() const;
    int32 GetScrollFadeMaskForTesting() const { return ScrollFadeMask; }
    int32 GetValuePulseCountForTesting() const { return ValuePulseCount; }
    int32 GetNativeValuePulseCountForTesting() const { return NativeValuePulseCount; }
    void ResetValuePulseCountForTesting() { ValuePulseCount = 0; }
    void ResetNativeValuePulseCountForTesting() { NativeValuePulseCount = 0; }
    void RefreshOptionsForTesting() { RefreshOptionsControls(); }
    /** One pad sting; the shell owns the shared throttle and the test seam. */
    void PlayHaptic(PaxHaptics::EKind Kind, float Scale = 1.f);
    /** Android selection/order accent, gated by platform, comfort switch and gain. */
    void PlayAndroidSelectionOrderHaptic(PaxHaptics::EKind Kind, float Scale = 1.f);
    void SetAndroidHapticPlatformForTesting(bool bAndroid) { AndroidHapticPlatformOverride = bAndroid ? 1 : 0; }
    void SetHapticSinkForTesting(TFunction<void(PaxHaptics::EKind, float)> InSink) { HapticSink = MoveTemp(InSink); }
    int32 GetHapticCountForTesting() const { return HapticCount; }
    void ResetHapticsForTesting() { HapticCount = 0; for (auto& Throttle : HapticThrottles) { Throttle.Last = -1.e9; } }
    float GetStudioIntroElapsedSeconds() const { return StudioElapsed; }
    void SkipStudioIntro();
    bool IsPointerOverControls(const FVector2D& DesktopPosition) const;
    bool IsInspectorExpanded() const;
    void SetInspectorExpanded(bool bExpanded);
    bool WantsShipPreview() const { return CurrentScreen == EPaxAppScreen::Shipyard && !bShipyardBuildView; }
    void SetOrderFeedback(const FString& Feedback);
    /** Visual twin of the order cue: flashes the feedback region for the cue length. */
    void FlashOrderResult(bool bAccepted);
    /** Resource flyout contract: one signed delta for 1.2 s per real booking. */
    static constexpr float ResourceFlyoutSeconds = 1.2f;
    bool IsResourceFlyoutVisibleForTesting() const;
    FString GetResourceFlyoutTextForTesting() const;
    /** True when this shell is actually painted in a window, not merely constructed. */
    bool IsRenderedOnScreen() const;
    /** May surfaces spend their table duration here (on screen, owned, motion on)? */
    bool SurfaceMotionOn() const;
    /** How many close collapses actually ran (each one exactly once). */
    int32 GetCloseCollapseCount() const { return CloseCollapseCount; }
    /** The one interactive section scroll on a front-end page, or null when it fits. */
    UScrollBox* GetMenuScrollOwner() const { return MenuScrollOwner; }
    USizeBox* GetMenuScrollMask() const { return MenuScrollMask; }
    void SetGamepadPresentation(bool bActive, bool bMapControls);
    /** Focus handoff: remembers the navigation-focused row per screen. */
    void RememberFocusedRow(UWidget* Row);
    /** True for the always-visible left rail and workspace-back rows. */
    bool IsNavigationButton(const UWidget* Widget) const;
    /** A pointer press on a rail row survives the screen change it triggers. */
    void ArmPointerFocus(UWidget* Target) { PointerFocusTarget=Target; }
    /** Paint-only: lights the card that owns Row (nullptr clears the previous one). */
    void FocusCardOf(UWidget* Row);
    void FocusGamepadControls(bool bForce = false);
    bool CycleGamepadWorkspace(int32 Direction);
    bool HandleGamepadBack();
    bool IsGamepadModalOpen() const;
    void FocusGamepadResearchCanvas();
    bool OpenGamepadTextEntry();
    void CloseGamepadTextEntry(bool bAccept);

    UPaxHoloSystemWidget* GetHoloSystemWidget() const {return HoloSystemWidget;}
    void SetHoloContext(APaxGalaxyMapActor* Map,UPaxOrbitCameraComponent* Orbit,
        APaxCampaignVisualsActor* Visuals,APaxHoloTableActor* WorldOverlay);
    const FPaxCampaignDesign& GetDraftDesign() const { return Draft; }
    const FPaxCampaignDesign& GetComparisonBaseDesign() const { return ComparisonBase; }
    const TArray<FPaxCampaignEvent>& GetFeedbackEvents() const { return FeedbackEvents; }
    void SetShipPreview(UTextureRenderTarget2D* Texture);
    FPaxAppScreenChanged OnScreenChanged;
    FPaxDraftDesignChanged OnDraftDesignChanged;
    FPaxPreviewInteraction OnPreviewInteraction;
    FPaxInspectorShipSelection OnInspectorShipSelected;
    FPaxFleetGroupRequest OnFleetGroupRequested;
    FPaxSystemFocusRequest OnSystemFocusRequested;

protected:
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
    virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event) override;
    virtual FReply NativeOnFocusReceived(const FGeometry& Geometry,const FFocusEvent& InFocusEvent) override;
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<UWidgetSwitcher> Pages;
    UPROPERTY() TObjectPtr<UVerticalBox> Header;
    UPROPERTY() TObjectPtr<UHorizontalBox> EventRail;
    UPROPERTY() TObjectPtr<UTextBlock> DesignComparisonText;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> DesignCostValues;
    UPROPERTY() TObjectPtr<UTextBlock> BattleReportSummaryText;
    UPROPERTY() TObjectPtr<UTextBlock> ShipInspectorOrderText;
    UPROPERTY() TObjectPtr<UBorder> NavigationFrame;
    UPROPERTY() TObjectPtr<UHorizontalBox> FleetTray;
    UPROPERTY() TObjectPtr<UTextBlock> FleetSelectionText;
    int32 JumpPreviewTarget = 0;
    FString JumpPreviewShort;
    FString JumpPreviewDetails;
    UPROPERTY() TObjectPtr<UTextBlock> RouteStatusText;
    UPROPERTY() TObjectPtr<UVerticalBox> RouteWaypointList;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> RoutePlanButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> RouteStartButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> RouteDiscardButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> RouteResumeButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> RouteCancelButton;
    uint64 RoutePanelSignature = 0;
    UPROPERTY() TObjectPtr<UTextBlock> AiBorderStatusText;
    UPROPERTY() TObjectPtr<UTextBlock> AiBorderDetailText;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> AiBorderFocusButton;
    int32 AiBorderEmpireId = 0;
    uint64 AiBorderPanelSignature = 0;
    UPROPERTY() TObjectPtr<UVerticalBox> FrontierSection;
    UPROPERTY() TObjectPtr<UTextBlock> FrontierStatusText;
    UPROPERTY() TObjectPtr<UTextBlock> FrontierDetailText;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FrontierEvacuateButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FrontierTradeButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FrontierDefendButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FrontierFocusButton;
    uint64 FrontierPanelSignature = 0;
    UPROPERTY() TObjectPtr<UVerticalBox> FreePortSection;
    UPROPERTY() TObjectPtr<UTextBlock> FreePortStatusText;
    UPROPERTY() TObjectPtr<UTextBlock> FreePortDetailText;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FreePortContractButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FreePortEscortButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FreePortBlockadeButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FreePortFocusButton;
    uint64 FreePortPanelSignature = 0;
    UPROPERTY() TObjectPtr<UVerticalBox> DecisionEventSection;
    UPROPERTY() TObjectPtr<UTextBlock> DecisionEventStatusText;
    UPROPERTY() TObjectPtr<UTextBlock> DecisionEventDetailText;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> DecisionEventOpenButton;
    bool bDecisionModalOpen = false;
    int32 DecisionModalEventId = 0;
    UPROPERTY() TObjectPtr<USizeBox> DecisionEventScrollSize;
    float DecisionEventScrollCap = -1.f;
    UPROPERTY() TObjectPtr<UPaxHoloSystemWidget> HoloSystemWidget;
    UPROPERTY() TObjectPtr<UVerticalBox> GalaxyStandardContent;
    UPROPERTY() TObjectPtr<UOverlay> GalaxyView;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> SystemMapNav;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> PlanetDirectoryNav;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> WorkspaceBackNav;
    UPROPERTY() TObjectPtr<UBorder> PlanetDirectoryFrame;
    UPROPERTY() TObjectPtr<UVerticalBox> PlanetDirectoryList;
    UPROPERTY() TObjectPtr<UTextBlock> PlanetDirectoryHeading;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> PlanetDirectoryButtons;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> NavigationButtons;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> FleetGroupButtons;
    UPROPERTY() TObjectPtr<UHorizontalBox> ResourceBand;
    UPROPERTY() TObjectPtr<UTextBlock> CurrencyLabel;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> ResourceValues;
    UPROPERTY() TObjectPtr<UTextBlock> ClockText;
    UPROPERTY() TObjectPtr<UTextBlock> StatusText;
    UPROPERTY() TObjectPtr<UTextBlock> ShipInspectorStatus;
    UPROPERTY() TObjectPtr<UTextBlock> ShipInspectorTitle;
    TWeakObjectPtr<UTextBlock> FleetOrderReadout;
    TMap<int32, TWeakObjectPtr<UTextBlock>> ShipyardJobReadouts;
    UPROPERTY() TObjectPtr<UBorder> StudioFrame;
    UPROPERTY() TObjectPtr<UImage> StudioIntroLogo;
    UPROPERTY() TObjectPtr<UBorder> FooterFrame;
    UPROPERTY() TObjectPtr<UBorder> InspectorFrame;
    UPROPERTY() TObjectPtr<USizeBox> InspectorSize;
    UPROPERTY() TObjectPtr<USizeBox> NavigationSize;
    TWeakObjectPtr<APaxGalaxyMapActor> NavigationMap;
    TArray<int32> PlanetDirectoryKey;
    TArray<int32> GalaxyInspectorKey;
    TMap<int32, TWeakObjectPtr<UPaxShellActionButton>> GalaxyDefenseButtons;
    TMap<int32, TWeakObjectPtr<UPaxShellActionButton>> GalaxyFleetTacticButtons;
    uint64 GalaxyViewGeneration = MAX_uint64;
    int32 NavigationFocus = 0;
    bool bPlanetDirectoryOpen = false;
    struct FWorkspaceLocation
    {
        EPaxAppScreen Screen = EPaxAppScreen::Galaxy;
        int32 SystemId = 0;
        int32 PlanetId = 0;
        float ScrollOffset = 0;
        bool bSystemView = false;
    };
    TArray<FWorkspaceLocation> WorkspaceHistory;
    bool bRestoringWorkspace = false;
    UPROPERTY() TObjectPtr<USizeBox> FeedbackSize;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> PauseButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> TempoButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> OrbitButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> TitleSave;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> TitleResume;
    UPROPERTY() TObjectPtr<UTextBlock> UpdateStatus;
    UPROPERTY() TObjectPtr<UVerticalBox> UpdateProgressHost;
    UPROPERTY() TObjectPtr<UProgressBar> UpdateProgress;
    UPROPERTY() TObjectPtr<UImage> MenuBackdrop;
    UPROPERTY() TObjectPtr<UWidget> TitleFallbackBackdrop;
    bool bTitleSceneVisible=false;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> UpdateCheckButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> UpdatePrimaryButton;
    bool bUpdateAutoCheckDone = false;
    int32 UpdateUiSignature = -1;
    void RefreshUpdateUi();
    void EnsureUpdateCheck();
    UPaxUpdateSubsystem* GetUpdateSubsystem() const;
    UPROPERTY() TMap<EPaxAppScreen, TObjectPtr<UVerticalBox>> Bodies;
    UPROPERTY() TMap<EPaxAppScreen, TObjectPtr<UScrollBox>> Scrolls;
    UPROPERTY() TObjectPtr<UEditableTextBox> SeedInput;
    UPROPERTY() TObjectPtr<UEditableTextBox> RaceNameInput;
    UPROPERTY() TObjectPtr<UComboBoxString> CustomBaseRaceChoice;
    UPROPERTY() TObjectPtr<UTextBlock> CustomBaseRaceInfo;
    UPROPERTY() TObjectPtr<UComboBoxString> SystemChoice;
    UPROPERTY() TObjectPtr<UEditableTextBox> DesignNameInput;
    UPROPERTY() TObjectPtr<UTextBlock> DesignSummary;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> DesignSave;
    UPROPERTY() TObjectPtr<UEditableTextBox> AddressInput;
    UPROPERTY() TObjectPtr<UImage> PreviewImage;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> PreviewTexture;
    UPROPERTY() TObjectPtr<UVerticalBox> ModalHost;
    UPROPERTY() TObjectPtr<UBorder> ModalFrame;
    UPROPERTY() TObjectPtr<UOverlay> ModalLayer;
    bool bHelpOpen = false;
    UPROPERTY() TObjectPtr<UOverlay> GamepadTextLayer;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> GamepadKeyboardFirstKey;
    UPROPERTY() TObjectPtr<UTextBlock> GamepadTextReadout;
    UPROPERTY() TObjectPtr<UTextBlock> GamepadHelpText;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> GamepadTextKeys;
    TWeakObjectPtr<UEditableTextBox> GamepadTextTarget;
    FString GamepadTextDraft;
    bool bGamepadUppercase = false;
    bool bGamepadPresentation = false;
    bool bGamepadMapPresentation = false;
    UPROPERTY() TObjectPtr<USizeBox> ModalWidth;
    TWeakObjectPtr<UPaxShellActionButton> ModalPreviousAction;
    UPROPERTY() TObjectPtr<UWrapBox> NewGameMenuDeck;
    UPROPERTY() TObjectPtr<UWrapBox> OptionsMenuDeck;
    UPROPERTY() TObjectPtr<UTextBlock> NewGameFeedback;
    UPROPERTY() TObjectPtr<UTextBlock> NewGameTraitBudget;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> NewGameFrontierButton;
    UPROPERTY() TMap<int32, TObjectPtr<UPaxShellActionButton>> NewGameRaceButtons;
    UPROPERTY() TMap<FName, TObjectPtr<UPaxShellActionButton>> OptionValues;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> OptionAudio;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> OptionThemes;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> OptionPauses;
    UPROPERTY() TObjectPtr<UTextBlock> OptionFeedback;
    // Front-end menu fold contract: the deck is a clipped viewport, never a scroll
    // owner. At most one section card may scroll its own content; its cap follows the
    // measured deck height so the card frame always ends above the fold with a buffer.
    UPROPERTY() TObjectPtr<UScrollBox> MenuScrollOwner;
    /** The one interactive section scroll each page owns; rebuilt pages replace it. */
    UPROPERTY() TMap<EPaxAppScreen, TObjectPtr<UScrollBox>> MenuScrollByScreen;
    /** Last tick geometry; headless shells have no painted cached geometry to read. */
    FGeometry LastTickGeometry;
    UPROPERTY() TObjectPtr<USizeBox> MenuScrollCard;
    UPROPERTY() TObjectPtr<UVerticalBox> MenuScrollFade;
    UPROPERTY() TObjectPtr<USizeBox> MenuScrollMask;
    float MenuScrollCardCap = -1.f;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> MenuHeadingTitles;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> MenuHeadingDescriptions;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> CompactHiddenTexts;
    UPROPERTY() TArray<TObjectPtr<UWidget>> CompactRowSpacing;
    void ResetMenuDensityTracking();
    void ApplyCompactMenuDensity();
    void ResolveHostLayout();
    void RefreshMenuCardBounds();
    UPROPERTY() TObjectPtr<UEditableTextBox> ResearchSearch;
    UPROPERTY() TObjectPtr<UEditableTextBox> QuickJumpInput;
    UPROPERTY() TObjectPtr<UVerticalBox> QuickJumpResults;
    UPROPERTY() TObjectPtr<UTextBlock> QuickJumpCount;
    UPROPERTY() TObjectPtr<UTextBlock> QuickJumpFeedback;
    UPROPERTY() TObjectPtr<UWidget> QuickJumpFooterHost;
    UPROPERTY() TObjectPtr<UWidget> HelpFooterHost;
    UPROPERTY() TObjectPtr<UWidgetSwitcher> ResearchViews;
    UPROPERTY() TObjectPtr<UPaxResearchGraphWidget> ResearchGraph;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> ResearchGraphTab;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> ResearchListTab;
    UPROPERTY() TObjectPtr<UComboBoxString> ResearchCategoryChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> ResearchLineChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> ResearchStatusChoice;
    UPROPERTY() TObjectPtr<UVerticalBox> ResearchList;
    UPROPERTY() TObjectPtr<UVerticalBox> ResearchDetails;
    UPROPERTY() TObjectPtr<UVerticalBox> ResearchFirstChoices;
    UPROPERTY() TObjectPtr<UTextBlock> ResearchCount;
    UPROPERTY() TObjectPtr<UTextBlock> ResearchRate;
    UPROPERTY() TObjectPtr<UTextBlock> ResearchCostText;
    UPROPERTY() TObjectPtr<UTextBlock> ResearchProgress;
    UPROPERTY() TObjectPtr<UProgressBar> ResearchProgressBar;
    UPROPERTY() TObjectPtr<UTextBlock> ResearchEta;
    UPROPERTY() TObjectPtr<UTextBlock> ResearchQueueEta;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> ResearchStart;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> ResearchControl;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> ResearchGoal;
    UPROPERTY() TObjectPtr<UWidget> CurrentResearchBanner;
    UPROPERTY() TObjectPtr<UTextBlock> CurrentResearchTitle;
    UPROPERTY() TObjectPtr<UTextBlock> CurrentResearchMeta;
    UPROPERTY() TObjectPtr<UProgressBar> CurrentResearchProgress;
    UPROPERTY() TObjectPtr<USizeBox> CampaignGoalStrip;
    UPROPERTY() TObjectPtr<UTextBlock> CampaignGoalTitle;
    UPROPERTY() TObjectPtr<UTextBlock> CampaignGoalStatus;
    UPROPERTY() TObjectPtr<UProgressBar> CampaignGoalProgress;
    UPROPERTY() TObjectPtr<UTextBlock> CampaignGoalRivalStatus;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> ResearchCategoryButtons;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> ResearchProjectButtons;
    UPROPERTY() TObjectPtr<UComboBoxString> AbilityPlanetChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> AbilityShipChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> AbilitySourceChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> AbilityEmpireChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> AbilityTechChoice;
    UPROPERTY() TObjectPtr<UEditableTextBox> AbilityAmountInput;

private:
    bool bStudioIntroActive=true;
    bool bStudioVisibleTickStarted=false;
    bool bInspectorExpanded=false;
    bool bShipInspector=false;
    bool bCompactViewport=false;
    float StudioElapsed=0.f;
    FVector2D LastLayoutSize=FVector2D(1920,1080);
    EPaxAppScreen CurrentScreen = EPaxAppScreen::Title;
    EPaxAppScreen ReturnScreen = EPaxAppScreen::Title;
    EPaxAppScreen MenuReturnScreen = EPaxAppScreen::Title;
    FPaxCampaignSetup Setup;
    FPaxCampaignDesign Draft;
    FPaxCampaignDesign ComparisonBase;
    FPaxCampaignDesign PreservedWorkingDraft;
    FPaxCampaignDesign PreservedComparisonBase;
    bool bHasComparisonBase=false;
    bool bHasPreservedWorkingDraft=false;
    TArray<FPaxCampaignEvent> FeedbackEvents;
    TMap<int32,FPaxCampaignEvent> FeedbackActions;
    uint64 FeedbackGeneration=0,FeedbackSequence=0,FeedbackRailSignature=MAX_uint64;
    int32 FeedbackPlayer=-1,FeedbackPage=0,NextFeedbackAction=1;
    uint64 SelectionOrderSignature=MAX_uint64;
    FString CachedSelectionOrder;
    FString SeedDraft = TEXT("42");
    FString CustomName = TEXT("Nova-Spezies");
    std::vector<int32_t> CustomTraits;
    int32 SelectedSystemId = 0;
    int32 SelectedPlanetId = 0;
    int32 SelectedShipId = 0;
    int32 SelectedDesignId = 0;
    int32 SelectedDesignRevision = 0;
    int32 SelectedBattleId = 0;
    // The report owns a lightweight local view state. It never enters the save or
    // the campaign domain; opening another report resets it.
    int32 BattleReportPage = 0, BattleReportBattleId = 0;
    bool bBattleReportReveal = false;
    bool bBattleReportOverviewReveal = false;
    int32 ReportAudioTriggerCount = 0;
    FString LastReportAudioCue;
    bool bPageDirty = false;
    float PageAge = 0;
    int32 PendingQuality = 2;
    int32 PendingWindowMode = 1;
    FString PendingResolution = TEXT("1920x1080");
    TArray<int32> FleetSelection;
    int32 SelectedFleetNumber = 0;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FleetGroupAssignMode;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> GalaxyAutoExploreButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FleetAutoExploreButton;
    bool bFleetGroupAssignmentArmed = false;
    int32 BuildingScopeFilter = 0;
    int32 BuildingPage = 0;
    int32 PartsPage = 0;
    /** 0 all, 1 weapons, 2 protection, 3 drive, 4 command/sensor. */
    int32 PartsFilter = 0;
    enum class EUnlockKind : uint8 { Building, Hull, Module, Core };
    int32 InspectedBuildingId = 0;
    int32 InspectedPartId = 0;
    EUnlockKind InspectedPartKind = EUnlockKind::Hull;
    bool bShipyardBuildView = false;
    FString LastOrderFeedback;
    FString LastShellFeedback;
    bool bShowLockedBuildings = false;
    int32 SelectedResearchId = 0;
    int32 ChronicleFilter = 0;
    FPaxResearchViewFilter ResearchFilter;
    std::vector<FPaxResearchViewState> ResearchStates;
    std::vector<int32_t> ResearchVisibleIds;
    uint64 ResearchSignature = 0;
    int32 LastResearchGoalQueueSize = 0;
    bool bResearchGoalCompletionSuggestion = false;
    int32 ObservedResearchGoalId = 0;
    FString ResearchGoalOutcomeNotice;
    TArray<PaxQuickJump::FPaxQuickJumpEntry> QuickJumpEntries;
    bool bResearchBannerKeyValid = false;
    FString ResearchBannerPulseKey;
    float ResearchBannerPulseAge = 10.f;
    bool bResearchBannerPulseActive = false;
    FLinearColor ResearchBannerBaseColor = FLinearColor::White;
    bool bResearchBuilt = false;
    bool bResearchExpanded = false;
    bool bUpdatingResearchControls = false;
    bool bUpdatingAbilityControls = false;
    int32 AbilityPlanetId = 0, AbilityShipId = 0, AbilitySourceId = 0, AbilityEmpireId = -1, AbilityTechId = 0;
    FString AbilityAmount = TEXT("10");

    void BuildShell();
    void UpdateCompactLayout(const FVector2D& Size);
    void ApplyInterfaceTheme(const FLinearColor& PreviousIvory, const FLinearColor& PreviousSecondary);
    void BuildTitle();
    void BuildNewGame();
    void SetNewGameFeedback(const FString& Message);
    void BuildSlots(bool bSave);
    void BuildMultiplayer();
    void BuildOptions();
    void RefreshOptionsControls();
    UWrapBox* MenuDeck(UVerticalBox* Parent, EPaxAppScreen Screen, FName ScrollName);
    TWeakObjectPtr<UWrapBox> SaveMenuDeck;
    TWeakObjectPtr<UWrapBox> LoadMenuDeck;
    TWeakObjectPtr<UWrapBox> LanMenuDeck;
    TWeakObjectPtr<UEditableTextBox> TransferPathInput;
    FString SaveTransferPath;
    FString PendingImportPath;
    UVerticalBox* MenuSection(UWrapBox* Deck, bool bScrollable = false);
    UVerticalBox* MenuActionCell(UHorizontalBox* Row);
    void AddMenuField(UVerticalBox* Parent, UWidget* Field, const FMargin& Margin);
    float MenuWrapWidth() const;
    void BuildGalaxy();
    void RefreshGalaxyOrderActions();
    void BuildRoutePanel(UVerticalBox* Content);
    void RefreshRoutePanel();
    void BuildAiBorderPanel(UVerticalBox* Content);
    void RefreshAiBorderPanel();
    void BuildFrontierPanel(UVerticalBox* Content);
    void RefreshFrontierPanel();
    void HandleFrontierAction(UPaxShellActionButton* Control);
    void HandleFrontierFocus(UPaxShellActionButton* Control);
    int32 FindFrontierShip(EPaxFrontierSectorChoice Choice) const;
    void BuildFreePortPanel(UVerticalBox* Content);
    void RefreshFreePortPanel();
    void HandleFreePortAction(UPaxShellActionButton* Control);
    void HandleFreePortFocus(UPaxShellActionButton* Control);
    int32 FindFreePortShip() const;
    void BuildDecisionEventPanel(UVerticalBox* Content);
    void RefreshDecisionEventPanel();
    void OpenDecisionEventCard();
    void MaybeOpenDecisionEventCard();
    // Own diplomacy card on the empire page; rebuilt with the page like the other panels.
    void BuildDiplomacyCard(UVerticalBox* Body, const FPaxCampaign& Domain, int32 Player);
    int32 GetNavigationSystemId() const;
    void RefreshMapNavigation();
    void SetPlanetDirectoryOpen(bool bOpen);
    void RefreshPlanetDirectory();
    bool NavigateWorkspaceBack();
    void BuildOpeningGoals(UOverlay* View);
    void BuildPlanningPause(UOverlay* View);
    void RefreshPlanningPause();
    bool bPlanningPauseActive=false;
    UPROPERTY() TObjectPtr<USizeBox> PlanningPauseFrame;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> PlanningStartButton;
    bool HandleOpeningAction(FName Action,int32 Id);
    bool bOpeningGoalsCollapsed=false;
    bool bOpeningGoalsChainFinished=false;
    UPROPERTY() TObjectPtr<USizeBox> OpeningGoalsFrame;
    UPROPERTY() TObjectPtr<USizeBox> OpeningGoalsDetailsSize;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> OpeningGoalsToggle;
    UPROPERTY() TObjectPtr<UVerticalBox> OpeningGoalsDetails;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> OpeningGoalButtons;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> OpeningGoalStatus;
    void BuildSalvageSignal(UVerticalBox* Content);
    void BuildSalvage(UOverlay* View);
    void RefreshSalvage();
    void HandleSalvageAction(UPaxShellActionButton* Control);
    int32 SalvageContextSystem = 0;
    UPROPERTY() TObjectPtr<USizeBox> SalvageFrame;
    UPROPERTY() TObjectPtr<UVerticalBox> SalvageOptions;
    UPROPERTY() TObjectPtr<UTextBlock> SalvageStatus;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> SalvageSignal;
    UPROPERTY() TObjectPtr<UTextBlock> SalvageSignalHint;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> SalvageMaterials;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> SalvageResearch;
    UPROPERTY() TObjectPtr<UTextBlock> SalvageResearchHint;
    void BuildDiscoverySignal(UVerticalBox* Content);
    void BuildDiscovery(UOverlay* View);
    void RefreshDiscovery();
    void HandleDiscoveryAction(UPaxShellActionButton* Control);
    int32 DiscoveryContextSystem = 0;
    UPROPERTY() TObjectPtr<USizeBox> DiscoveryFrame;
    UPROPERTY() TObjectPtr<UVerticalBox> DiscoveryOptions;
    UPROPERTY() TObjectPtr<UVerticalBox> DiscoveryChoices;
    UPROPERTY() TObjectPtr<UTextBlock> DiscoveryStatus;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> DiscoverySignal;
    UPROPERTY() TObjectPtr<UTextBlock> DiscoverySignalHint;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> DiscoveryNavigate;
    UPROPERTY() TObjectPtr<UTextBlock> DiscoveryNavigateHint;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> DiscoveryMaterials;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> DiscoverySensorData;
    void BuildPlanet();
    TArray<int32> PlanetInspectorKey() const;
    void RefreshPlanetInspector();
    void RefreshPlanetJobs(const FPaxCampaign& Domain, int32 PlanetId);
    void RefreshShipyardJobTimes();
    FPaxCampaignResult PreparePlanetAssault(FName Action, const FPaxCampaignPlanet& Planet, FPaxCampaignCommand& Order) const;
    TArray<int32> PlanetInspectorState;
    TArray<TWeakObjectPtr<UTextBlock>> PlanetMetrics;
    struct FPlanetJobReadout
    {
        int32 Id = 0;
        bool bQueued = false;
        TWeakObjectPtr<UTextBlock> Remaining;
        TWeakObjectPtr<UProgressBar> Progress;
    };
    TWeakObjectPtr<UVerticalBox> PlanetJobsPanel;
    TArray<FPlanetJobReadout> PlanetJobReadouts;
    struct FPlanetJobTarget
    {
        int32 PlanetId;
        int32 JobId;
    };
    TOptional<FPlanetJobTarget> YardJobToReveal;
    struct FPlanetBuildingTarget
    {
        int32 PlanetId;
        int32 BuildingId;
    };
    TOptional<FPlanetBuildingTarget> BuildingOfferToReveal;
    TArray<TWeakObjectPtr<UPaxShellActionButton>> PlanetCommands;
    TWeakObjectPtr<UTextBlock> PlanetSiegeReadout;
    TWeakObjectPtr<UTextBlock> PlanetBombardReadout;
    TWeakObjectPtr<UTextBlock> PlanetLandingReadout;
    void BuildResearch();
    void RefreshResearch();
    void RefreshResearchList();
    void RefreshResearchGraph();
    void SelectResearchProject(int32 TechId);
    void RefreshResearchDetails();
    void BuildResearchQueuePanel();
    void RefreshResearchProgress();
    void SelectResearch(int32 TechId);
    bool HandleResearchAction(UPaxShellActionButton* Button);
    bool NavigateUnlock(EUnlockKind Kind,int32 DefinitionId);
    std::vector<const FPaxCampaignBuildingDefinition*> BuildingOffers() const;
    bool ApplyInspectedPart();
    void PrimeFeedbackCursor();
    void CollectFeedbackEvents();
    bool IsRelevantFeedback(const FPaxCampaignEvent& Event) const;
    void RefreshFeedbackRail();
    bool HandleFeedbackAction(UPaxShellActionButton* Control);
    void RefreshDesignComparison();
    bool StartInspectedHullCopy();
    void RestoreWorkingDraft();
    void BuildBattleReport(UVerticalBox* Parent,int32 BattleId,UVerticalBox* ActionsHost = nullptr);
    void BuildBattleReportActions(UVerticalBox* Host,const FPaxCampaignBattleReport& Report);
    void BuildBattleReportScorecard(UVerticalBox* Parent,const FPaxCampaignBattleReport& Report);
    UPaxShellActionButton* GridButton(UHorizontalBox* Row,const FString& Label,FName Action,int32 Id = 0,
        EPaxUiTone Tone = static_cast<EPaxUiTone>(0),bool bSelected = false,FName Name = NAME_None);
    void PlayReportCue(EPaxReportInteraction Interaction,int32 Context);
    void CloseBattleReport();
    FString DescribeShipOrder(const FPaxCampaignShip& Ship) const;
    FString DescribeTactic(EPaxCampaignTactic Tactic) const;
    /** One-line stance core values for inline rows; the full stance and counter list stays in DescribeTactic. */
    FString DescribeTacticCompact(EPaxCampaignTactic Tactic) const;
    FString DescribeTacticTitle(EPaxCampaignTactic Tactic) const;
    FString DescribeTacticDoctrine(EPaxCampaignTactic Tactic) const;
    FString DescribeTacticMeta(EPaxCampaignTactic Tactic) const;
    /** Explicit target first, otherwise the first live hostile in the same battle. */
    const FPaxCampaignShip* BattleTacticTarget(const FPaxCampaign& Domain, const FPaxCampaignShip& Selected) const;
    void ShowUiFeedback(const FString& Message);
    void RefreshFleetTray();
    void BuildShipyard();
    void BuildFleet();
    void BuildBattle();
    void BuildEmpire();
    FPaxCampaignCommand AbilityCommand(int32 AbilityId) const;
    void RefreshPage();
    void FadeWorkspace(UWidget* Surface, EPaxMotion Kind = EPaxMotion::Panel);
    /** Starts a paint-only row entrance for a newly shown menu page. */
    void BeginMenuStagger(UWidget* Surface);
    void TickMenuStagger(float DeltaTime);
    void EndMenuStagger();
    void TickOrderFlash(float DeltaTime);
    void HideResourceFlyout();
    /** Paints one frame of the running order-result reaction onto the status line. */
    void PaintOrderFlash(UTextBlock& Text, float AgeSeconds);
    /** Drops the reaction and puts the line back on its authored colour and origin. */
    void EndOrderFlash();
    /** Eases a surface out through the shared motion table, then collapses it. */
    void CloseSurface(UWidget* Surface, EPaxMotion Kind, TFunction<void()> OnCollapsed = nullptr);
    void TickMenuMotion(float DeltaTime);
    /** Paint-only focus frame and cue for engine-default controls (combo, check, slider, input). */
    void TickFocusLanguage();
    void BindNativeCue(UWidget* Control);
    void NoteNativeCue();
public:
    /** Paint-only edge fades for every scroll box on the page, recomputed per frame. */
    void TickScrollFades();
    void CollectScrollAreas();
    void RefreshDecisionEventCardBounds();
    /** One flash on the row that carries the changed option value. */
    void PulseOptionValue(UPaxShellActionButton* Control);
    /** A native control committed a real, interactive value change. */
    void NoteNativeValue(UWidget* Control, FName Cue);
    double CueNow() const;
    // Read-back accessors for capture evidence and UI contracts; they never mutate the shell.
    FString GetBattleTacticTitle() const;
    FString GetBattleTacticDoctrine() const;
    FString GetBattleTacticMeta() const;
    FString GetBattleTacticClash() const;
    FString GetBattleTacticColorHex() const;
    /** Short, player-facing read-out for the four tactical clash characters. */
    static FString DescribeTacticClash(EPaxTacticClashResult Result);
private:
    void ShowProgress(UProgressBar* Bar, float Target);
    TWeakObjectPtr<UWidget> FadingWorkspace;
    TArray<TWeakObjectPtr<UWidget>> StaggerWidgets;
    /** Step for the current list; short lists keep the authored 28 ms. */
    float StaggerStep = 0.f;
    float StaggerAge = -1.f;
    /** Last row with navigation focus per screen, for the return visit. */
    TMap<EPaxAppScreen, TWeakObjectPtr<UWidget>> LastScreenFocus;
    TWeakObjectPtr<UWidget> PointerFocusTarget;
    /** The card currently carrying the focus context light. */
    TWeakObjectPtr<UPaxHullPanel> FocusContextCard;
    /** Full-screen paint layer for the native focus ring; it never takes layout space. */
    UPROPERTY(Transient) TObjectPtr<UPaxFocusOverlay> FocusOverlay;
    TWeakPtr<SWidget> LastFocusWidget;
    TWeakObjectPtr<UWidget> FocusedNativeControl;
    TSet<TWeakObjectPtr<UWidget>> CueBoundControls;
    UPROPERTY(Transient) TArray<TObjectPtr<UPaxNativeCueBinder>> NativeCueBinders;
    /** True while the context light was put there by a native control, so a button
     *  that owns its own context is never cleared by the native path. */
    bool bHadNativeFocus = false;
    PaxUiMotion::FPaxCueThrottle SliderCueThrottle;
    /** <0 reads the wall clock; tests inject a deterministic one. */
    double CueClock = -1.;
    int32 NativeCueCount = 0;
    int32 ValuePulseCount = 0;
    int32 NativeValuePulseCount = 0;
    TFunction<void(PaxHaptics::EKind, float)> HapticSink;
    int32 AndroidHapticPlatformOverride = -1;
    int32 HapticCount = 0;
    PaxUiMotion::FPaxCueThrottle HapticThrottles[static_cast<int32>(PaxHaptics::EKind::Count)];
    bool CanAcceptUserPress(double Now, const UPaxShellActionButton* Button) const;
    void TickInputBuffer();
    void TickFocusReveal();
    struct FPaxFocusReveal
    {
        TWeakObjectPtr<UScrollBox> Scroll;
        float From = 0.f;
        float To = 0.f;
        double Start = 0.;
    };
    FPaxFocusReveal FocusReveal;
    TWeakObjectPtr<UWidget> PendingFocusReveal;
    TWeakObjectPtr<UScrollBox> DecisionEventScrollOwner;
    TWeakObjectPtr<UPaxShellActionButton> WrappedFirstRow;
    TWeakObjectPtr<UPaxShellActionButton> WrappedLastRow;
    TArray<TWeakObjectPtr<UPaxShellActionButton>> MenuNavigationRows;
    int32 FocusRevealAttempts = 0;
    int32 FocusRevealCount = 0;
    bool bMenuNavigationDirty = false;
    FPaxInputBuffer InputBuffer;
    TWeakObjectPtr<UPaxShellActionButton> PendingPressButton;
    EPaxAppScreen PendingPressScreen = EPaxAppScreen::Title;
    double InputAcceptAfter = 0.;
    /** Per-row cooldown: the same row cannot fire twice from one double tap. */
    TMap<TWeakObjectPtr<UPaxShellActionButton>, double> PressReadyAt;
    int32 PressSerial = 0;
    int32 UserPressCount = 0;
    int32 BufferedPressCount = 0;
    int32 ExecutedPressCount = 0;
    /** Full-screen paint layer for scroll edge fades; no scroll box owns a slot in it. */
    UPROPERTY(Transient) TObjectPtr<UPaxScrollFadeOverlay> ScrollFadeOverlay;
    TArray<TWeakObjectPtr<UScrollBox>> ScrollAreas;
    bool bScrollAreasDirty = true;
    int32 ScrollFadeMask = 0;
    float FadeAge = 0.f;
    EPaxMotion FadeMotion = EPaxMotion::Panel;
    /** <0 = idle; otherwise the age of the running order-result flash in seconds. */
    float OrderFlashAge = -1.f;
    bool bOrderFlashAccepted = true;
    FLinearColor OrderFlashBaseColor = FLinearColor::White;
    TWeakObjectPtr<UTextBlock> OrderFlashTarget;
    UPROPERTY() TObjectPtr<UTextBlock> ResourceFlyout;
    float ResourceFlyoutAge = -1.f;
    int64 PreviousResourceStock[4] = {0, 0, 0, 0};
    int32 PreviousResourceEmpire = -1;
    bool bHasPreviousResourceStock = false;
    /** The one surface currently easing out; opening it again cancels the tween. */
    PaxUiMotion::FPaxSurfaceTween ClosingSurface;
    int32 CloseCollapseCount = 0;
    friend struct FPaxScreenSwitchTestAccess;
    void CancelPendingScreenSwitch();
    void CommitPendingScreenSwitch();
    bool bScreenSwitchPending = false;
    bool bCommittingScreenSwitch = false;
    EPaxAppScreen PendingScreen = EPaxAppScreen::Title;
    ESlateVisibility ScreenSwitchRestoreVisibility = ESlateVisibility::Visible;
    FDelegateHandle ScreenSwitchFrameHandle;
    struct FProgressMotion { float Start = 0.f, Target = 0.f, Age = 0.f; };
    TMap<TWeakObjectPtr<UProgressBar>, FProgressMotion> ProgressMotions;
    bool RefreshLiveWorkspace();
    void RefreshDiplomacyCountdown(const FPaxCampaign& Domain);
    void RefreshAutoExploreButton(UPaxShellActionButton* Control, int32 ShipId);
    TArray<int32> WorkspaceStructure() const;
    // bFixedTarget keeps the command target stored in the gate (diplomacy card rows) instead of
    // reading the ability pickers. bHintWhenLocked keeps the readout as a visible lock reason,
    // collapses it while the command is free and follows the action tone on enable changes.
    void BindWorkspaceGate(UPaxShellActionButton* Control, const FPaxCampaignCommand& Command,
        UTextBlock* Readout = nullptr, const FString& AvailableHint = FString(), bool bWaitForNetwork = false,
        bool bFixedTarget = false, bool bHintWhenLocked = false);
    struct FWorkspaceGate
    {
        TWeakObjectPtr<UPaxShellActionButton> Control;
        TWeakObjectPtr<UTextBlock> Readout;
        FPaxCampaignCommand Command;
        FString AvailableHint;
        bool bWaitForNetwork = false;
        bool bFixedTarget = false;
        bool bHintWhenLocked = false;
    };
    TArray<FWorkspaceGate> WorkspaceGates;
    TArray<int32> WorkspaceKey;
    EPaxAppScreen WorkspaceGateScreen = EPaxAppScreen::Title;
    TWeakObjectPtr<UTextBlock> FleetVitals;
    TWeakObjectPtr<UTextBlock> DiplomacyPendingText;
    TMap<int32, TWeakObjectPtr<UTextBlock>> BattleVitals;
    TWeakObjectPtr<UBorder> BattleConditionCard;
    TWeakObjectPtr<UTextBlock> BattleConditionState;
    TWeakObjectPtr<UTextBlock> BattleConditionHullValue;
    TWeakObjectPtr<UTextBlock> BattleConditionShieldValue;
    TWeakObjectPtr<UProgressBar> BattleConditionHullBar;
    TWeakObjectPtr<UProgressBar> BattleConditionShieldBar;
    TWeakObjectPtr<UTextBlock> BattleOrderState;
    TWeakObjectPtr<UTextBlock> BattleWeaponState;
    TWeakObjectPtr<UBorder> BattleTacticCard;
    TWeakObjectPtr<UBorder> BattleTacticRail;
    TWeakObjectPtr<UTextBlock> BattleTacticTitle;
    TWeakObjectPtr<UTextBlock> BattleTacticReadout;
    TWeakObjectPtr<UTextBlock> BattleTacticMeta;
    TWeakObjectPtr<UTextBlock> BattleTacticClash;
    TWeakObjectPtr<UTextBlock> BattleExplicitTarget;
    TWeakObjectPtr<UTextBlock> BattleEscortState;
    void RefreshBattleReadouts(const FPaxCampaign& Domain);
    void RefreshHeader();
    void RefreshCampaignGoalStrip();
    void RefreshDraftSummary();
    void CaptureSetupForm();
    void PickDefaults();
    void HandleAction(UPaxShellActionButton* Button);
    void HandleCampaignChanged();
    void HandleCampaignReplaced();
    void HandleClockChanged();
    void FocusStrategyInput();
    bool HasEditingInteraction() const;
    bool Submit(FPaxCampaignCommand Command);
    FPaxCampaignCommand Command(EPaxCampaignCommandKind Kind) const;
    FPaxCampaignCommand MakeOrbitDefenseCommand(int32 PlanetId) const;
    FPaxCampaignCommand MakeEscortCommand(int32 TargetShipId) const;
    FPaxCampaignCommand MakeBattleSelectionCommand(EPaxCampaignCommandKind Kind) const;
    FPaxCampaignCommand MakeAutoResolveCommand(int32 BattleId) const;
    void NotifyResult(bool bSuccess, const FString& SuccessText);
    void Confirm(const FString& Message, FName Action, int32 Id, UPaxShellActionButton* PreviousAction);
    void OpenModal(UPaxShellActionButton* PreviousAction, UWidget* InitialFocus);
    void CloseModal(bool bRestoreFocus = true);
    void OpenHelp();
    /** Returns focus to a rebuilt setup control after a page refresh. */
    void RestoreSetupFocus(bool bHadFocus, UPaxShellActionButton* Replacement);
    void OpenQuickJump();
    void RefreshQuickJumpResults();
    void AddQuickJumpResult(UVerticalBox* Parent, const PaxQuickJump::FPaxQuickJumpEntry& Entry, int32 Index);
    void ExecuteQuickJump(PaxQuickJump::EPaxQuickJumpKind Kind, int32 EntityId);
    void ExecuteQuickJumpGoal(int32 TechId);
    void ShowQuickJumpFeedback(const FString& Message);
    void TickResearchBannerPulse(float DeltaSeconds);
    UFUNCTION() void HandleQuickJumpChanged(const FText& Value);
    UFUNCTION() void HandleQuickJumpCommitted(const FText& Value, ETextCommit::Type CommitMethod);
    bool HandleGamepadTextAction(UPaxShellActionButton* Control);
    void RefreshGamepadHelp();
    UVerticalBox* NewPage(EPaxAppScreen Screen, FName Name);
    const TCHAR* CampaignCurrencyCaption() const;
    UTextBlock* Text(UVerticalBox* Parent, const FString& Value, int32 Size = 16,
        bool bSecondary = false, FName Name = NAME_None);
    UTextBlock* AddMetric(UHorizontalBox* Parent, const TCHAR* Label, EPaxUiMetric Metric,
        int32 ValueSize, bool bStacked, FName ValueName = NAME_None, FName CaptionName = NAME_None);
    void AddCostReadout(UVerticalBox* Parent, const FPaxCampaignStock& Stock);
    USizeBox* PixelGlyph(EPaxUiGlyph Symbol, const FLinearColor& Tint, int32 Extent);
    static FName GlyphColorRole(FName Action, int32 Id);
    UPaxShellActionButton* Button(UVerticalBox* Parent, const FString& Label,
        FName Action, int32 Id = 0, int32 Aux = 0, FName Name = NAME_None,
        bool bEnabled = true, const FString& Reason = FString());
    void ApplyActionHint(UPaxShellActionButton* Control, bool bEnabled, const FString& Hint,
        UTextBlock* VisibleHint = nullptr, const FString& TooltipCaption = FString());
    void Heading(UVerticalBox* Parent, const FString& Title, const FString& Description);
    UHorizontalBox* Columns(UVerticalBox* Parent, float Height = 0.f);
    UVerticalBox* Column(UHorizontalBox* Parent, float Width = 0.f, UVerticalBox** FixedHeader = nullptr, UVerticalBox** FixedFooter = nullptr);
    UEditableTextBox* Input(UVerticalBox* Parent, const FString& Value,
        const FString& Hint, FName Name = NAME_None);
    FString Availability(const FPaxCampaignResult& Result) const;
    FString AbilityLockReason(const FPaxCampaign& Domain, int32 Player, int32 AbilityId, const FPaxCampaignResult& Result) const;
    FString TechRequirement(int32 TechId) const;
    void StyleChoice(UComboBoxString* Choice);
    UFUNCTION() UWidget* CreateChoiceEntry(FString Item);
    UFUNCTION() void HandleDesignNameCommitted(const FText& Name, ETextCommit::Type Method);
    UFUNCTION() void HandleCustomBaseRaceChanged(FString Value, ESelectInfo::Type Method);
    UFUNCTION() void HandleResearchSearchChanged(const FText& Value);
    UFUNCTION() void HandleResearchCategoryChanged(FString Value, ESelectInfo::Type Method);
    UFUNCTION() UWidget* CreateResearchCategoryEntry(FString Item);
    UFUNCTION() void HandleResearchLineChanged(FString Value, ESelectInfo::Type Method);
    UFUNCTION() void HandleResearchStatusChanged(FString Value, ESelectInfo::Type Method);
    UFUNCTION() void HandleAbilityTargetChanged(FString Value, ESelectInfo::Type Method);
    UFUNCTION() void HandleAbilityAmountChanged(const FText& Value);

    void BuildCampaignOutcomeOverlay(UOverlay* Root);
    void RefreshCampaignOutcomeOverlay();
    bool IsCampaignOutcomeOpen() const;
    UFUNCTION() void DismissCampaignOutcome();
    UFUNCTION() void LeaveFinishedCampaign();

    UPROPERTY() TObjectPtr<UBorder> OutcomeBackdrop;
    UPROPERTY() TObjectPtr<UTextBlock> OutcomeTitle;
    UPROPERTY() TObjectPtr<UTextBlock> OutcomeSummary;
    UPROPERTY() TObjectPtr<UTextBlock> OutcomeStatistics;
    UPROPERTY() TObjectPtr<UTextBlock> OutcomeHighlights;
    UPROPERTY() TObjectPtr<UButton> OutcomeReviewButton;
    EPaxCampaignOutcome LastDisplayedOutcome = EPaxCampaignOutcome::Ongoing;
    uint64 OutcomeGeneration = 0;
    bool bOutcomeDismissed = false;
};
