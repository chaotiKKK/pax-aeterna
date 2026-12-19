#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "FPaxCampaign.h"
#include "PaxTacticalHudWidget.generated.h"
class UPaxAppShellWidget;
class UPaxCampaignSubsystem;
class APaxGalaxyPlayerController;
class UCanvasPanel;
class UBorder;
class UComboBoxString;
class UTextBlock;
class USizeBox;
class UPaxShellActionButton;
enum class EPaxAppScreen : uint8;

enum class EPaxTacticalOrder : uint8 { None,Move,Attack,Colonize,Orbit,Escort };
DECLARE_DELEGATE_TwoParams(FPaxTacticalBattlePoint,int32,int32);

/** Context radar: real system navigation and sensor-filtered combat contacts. */
UCLASS()
class PAXGAME_API UPaxTacticalRadarWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    void SetContext(UPaxAppShellWidget* Shell,UPaxCampaignSubsystem* Session);
    void Refresh();
    void SetZoom(int32 Level);
    void SetMovementTargeting(bool bEnabled);
    FPaxTacticalBattlePoint OnBattlePoint;
protected:
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event) override;
    virtual FReply NativeOnTouchStarted(const FGeometry& Geometry,const FPointerEvent& Event) override;
    virtual int32 NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& CullingRect,
        FSlateWindowElementList& Elements,int32 LayerId,const FWidgetStyle& Style,bool bParentEnabled) const override;
private:
    UPROPERTY() TObjectPtr<UPaxAppShellWidget> Shell;
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<UCanvasPanel> Canvas;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> SystemButtons;
    UPROPERTY() TMap<int32,TObjectPtr<UPaxShellActionButton>> ShipButtons;
    FBox2D MapBounds;
    int32 Zoom=0,ActiveBattle=0;
    bool bMovementTargeting=false;
    void Pick(UPaxShellActionButton* Button);
    FVector2D Project(FVector2D Point) const;
};

/** Optional shortcuts; normal map left-selection/right-orders remain primary. */
UCLASS()
class PAXGAME_API UPaxTacticalHudWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeTick(const FGeometry& Geometry,float DeltaSeconds) override;
    virtual void NativeDestruct() override;
    void SetContext(UPaxAppShellWidget* Shell,UPaxCampaignSubsystem* Session);
    void Refresh();
    bool IsPointerOverControls(const FVector2D& AbsolutePosition) const;
    void ApplyOverlayLayout(float ViewportWidth, float ViewportHeight, float TextScale);
    void CollectVisibleHudBounds(TArray<FBox2D>& OutBounds) const;
    bool HasEditingInteraction() const;
    bool DismissTargetPicker();
    bool HandleHotkey(const FKeyEvent& Event);
    FString GetStatusTextForTesting() const;
    /** Readiness of the selected ships, or empty when none are live. */
    static FString ReadinessSummary(const FPaxCampaignState& State,const TArray<int32>& ShipIds);
    /** The player's failed barriers in one battle, or empty when all are live. */
    static FString ShieldBreakHint(const FPaxCampaignState& State,int32 BattleId,int32 PlayerEmpireId);
private:
    struct FTarget { int32 Id=0;FString Name; };
    UPROPERTY() TObjectPtr<UPaxAppShellWidget> Shell;
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<UPaxTacticalRadarWidget> Radar;
    UPROPERTY() TObjectPtr<UBorder> TargetPanel;
    UPROPERTY() TObjectPtr<USizeBox> TargetCardSize;
    UPROPERTY() TObjectPtr<UComboBoxString> TargetChoice;
    UPROPERTY() TObjectPtr<UTextBlock> TargetTitle;
    UPROPERTY() TObjectPtr<UTextBlock> Status;
    UPROPERTY() TObjectPtr<UTextBlock> Readiness;
    UPROPERTY() TObjectPtr<UTextBlock> RadarCaption;
    UPROPERTY() TObjectPtr<UBorder> RadarPanel;
    UPROPERTY() TObjectPtr<UBorder> CommandPanel;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> Confirm;
    UPROPERTY() TMap<FName,TObjectPtr<UPaxShellActionButton>> Cards;
    TArray<FTarget> Targets;
    EPaxTacticalOrder Order=EPaxTacticalOrder::None;
    float RefreshSeconds=0.f;
    int32 RadarZoom=0;
    bool bRadarSuppressed=false;
    void UpdateControlVisibility();
    void Activate(UPaxShellActionButton* Button);
    void OpenTargets(EPaxTacticalOrder Kind);
    void ConfirmTarget();
    void MoveToBattlePoint(int32 X,int32 Y);
    void ScreenChanged(EPaxAppScreen Screen);
    TArray<int32> SelectedShips() const;
    FPaxCampaignCommand MakeCommand(int32 TargetId) const;
    UFUNCTION() void TargetChanged(FString Value,ESelectInfo::Type Selection);
};
