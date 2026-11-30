#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxSectorSurvivalWidget.generated.h"
class APaxSectorSurvivalPlayerController;
class APaxSectorSurvivalGameState;
class UTextBlock;
class UBorder;
class UProgressBar;
class USizeBox;
class UScrollBox;
class UHorizontalBox;
class UPaxShellActionButton;
class UPaxUiGlyph;
enum class EPaxUiGlyph : uint8;

/** Retained arena HUD and personal shop. Refreshes values without rebuilding controls. */
UCLASS()
class PAXGAME_API UPaxSectorSurvivalWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    void InitWithController(APaxSectorSurvivalPlayerController* Controller);
    void RefreshView();
    void ToggleMenu();
    void HandleControllerBack();
    bool IsMenuOpen() const { return bMenuOpen; }
protected:
    virtual void NativeTick(const FGeometry& Geometry,float DeltaTime) override;
    virtual void NativeDestruct() override;
    virtual int32 NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& CullingRect,FSlateWindowElementList& Elements,int32 LayerId,const FWidgetStyle& Style,bool bParentEnabled) const override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override;
    virtual FReply NativeOnTouchStarted(const FGeometry& Geometry,const FPointerEvent& Event) override;
    virtual FReply NativeOnTouchMoved(const FGeometry& Geometry,const FPointerEvent& Event) override;
    virtual FReply NativeOnTouchEnded(const FGeometry& Geometry,const FPointerEvent& Event) override;
    virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& Event) override;
private:
    friend class FPaxSurvivalTouchPhaseTest;
    using FViewStamp=TArray<int64,TInlineAllocator<128>>;
    UPROPERTY() TObjectPtr<APaxSectorSurvivalPlayerController> OwnerController;
    UPROPERTY() TObjectPtr<UTextBlock> PhaseLabel;
    UPROPERTY() TObjectPtr<UTextBlock> TimerLabel;
    UPROPERTY() TObjectPtr<UTextBlock> VitalsLabel;
    UPROPERTY() TObjectPtr<UHorizontalBox> VitalsRow;
    UPROPERTY() TObjectPtr<UTextBlock> HealthValue;
    UPROPERTY() TObjectPtr<UPaxUiGlyph> HealthGlyph;
    UPROPERTY() TObjectPtr<UTextBlock> ShieldValue;
    UPROPERTY() TObjectPtr<UTextBlock> ExperienceValue;
    UPROPERTY() TObjectPtr<UTextBlock> EconomyLabel;
    UPROPERTY() TObjectPtr<UTextBlock> KillsLabel;
    UPROPERTY() TObjectPtr<UTextBlock> FirstPilotStatus;
    UPROPERTY() TObjectPtr<UTextBlock> SecondPilotStatus;
    UPROPERTY() TObjectPtr<UTextBlock> FirstPilotMarker;
    UPROPERTY() TObjectPtr<UTextBlock> SecondPilotMarker;
    UPROPERTY() TObjectPtr<UTextBlock> ShopSeatCaption;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> FirstShopSeat;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> SecondShopSeat;
    UPROPERTY() TObjectPtr<UTextBlock> FeedbackLabel;
    UPROPERTY() TObjectPtr<UTextBlock> PanelTitle;
    UPROPERTY() TObjectPtr<UTextBlock> PanelDetail;
    UPROPERTY() TObjectPtr<UTextBlock> TeamLabel;
    UPROPERTY() TObjectPtr<UTextBlock> BuildDetails;
    UPROPERTY() TObjectPtr<UTextBlock> BuildPilot;
    UPROPERTY() TObjectPtr<UTextBlock> BuildWeapons;
    UPROPERTY() TObjectPtr<UScrollBox> OffersScroll;
    UPROPERTY() TObjectPtr<UScrollBox> BuildScroll;
    UPROPERTY() TObjectPtr<UTextBlock> BuildLabel;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> BuildButton;
    UPROPERTY() TObjectPtr<UProgressBar> HealthBar;
    UPROPERTY() TObjectPtr<UProgressBar> ShieldBar;
    UPROPERTY() TObjectPtr<UProgressBar> ExperienceBar;
    UPROPERTY() TObjectPtr<UBorder> PhasePanel;
    UPROPERTY() TObjectPtr<USizeBox> PhaseSize;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> ReadyButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> RerollButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> PauseButton;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> AbilityButton;
    UPROPERTY() TObjectPtr<UTextBlock> AbilityLabel;
    UPROPERTY() TObjectPtr<UProgressBar> AbilityCooldownBar;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> OfferButtons;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> OfferLabels;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> OfferPrices;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> OfferEffects;
    UPROPERTY() TArray<TObjectPtr<UPaxUiGlyph>> OfferGlyphs;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> WeaponButtons;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> WeaponLabels;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> WeaponRanks;
    UPROPERTY() TArray<TObjectPtr<USizeBox>> WeaponSizes;
    UPROPERTY() TObjectPtr<UTextBlock> ReadyLabel;
    UPROPERTY() TObjectPtr<UTextBlock> PauseLabel;
    UPROPERTY() TObjectPtr<UTextBlock> RerollLabel;
    UPROPERTY() TObjectPtr<UBorder> MenuLayer;
    UPROPERTY() TObjectPtr<UBorder> MenuPanel;
    UPROPERTY() TObjectPtr<USizeBox> MenuSize;
    UPROPERTY() TObjectPtr<UTextBlock> MenuTitle;
    UPROPERTY() TObjectPtr<UTextBlock> MenuDetail;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> MenuContinue;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> MenuLeave;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> MenuConfirm;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> MenuCancel;
    TWeakObjectPtr<APaxSectorSurvivalGameState> SnapshotSource;
    FDelegateHandle SnapshotHandle,SeatHandle;
    FViewStamp LastView;
    FViewStamp LastOfferView;
    FViewStamp LastBuildView;
    FVector2D LastLayoutSize=FVector2D(-1,-1);
    FString LastActionError;
    int32 ConnectedPadMask=0;
    int32 ActiveAbilitySeat=1;
    bool bViewDirty=true;
    float HealthTarget=0.f,ShieldTarget=0.f,ExperienceTarget=0.f;
    float PhaseFadeAge=1.f,MenuFadeAge=1.f;
    bool bPanelWasVisible=false;
    bool bBuildView=false;
    int32 ShownShopPlayerId=0;
    bool bMenuOpen=false,bConfirmLeave=false,bPausedByMenu=false,bMenuClosing=false;
    int32 MovePointer=INDEX_NONE,AimPointer=INDEX_NONE;
    FVector2D MoveOrigin=FVector2D::ZeroVector,AimOrigin=FVector2D::ZeroVector;
    FVector2D MovePadDelta=FVector2D::ZeroVector,AimPadDelta=FVector2D::ZeroVector;
    UTextBlock* Text(const FString& Value,int32 Size=16);
    UPaxUiGlyph* Glyph(EPaxUiGlyph Kind,const FLinearColor& Color);
    UPaxShellActionButton* Button(const FString& Label,FName Action,int32 Id,UTextBlock*& OutLabel);
    UPaxShellActionButton* Button(const FString& Label,FName Action,int32 Id,TObjectPtr<UTextBlock>& OutLabel)
    {
        UTextBlock* Value=nullptr;
        auto* Result=Button(Label,Action,Id,Value);
        OutLabel=Value;return Result;
    }
    void Activate(UPaxShellActionButton* Button);
    APaxSectorSurvivalPlayerController* GetShopController() const;
    void UpdateCoopPilotMarkers();
    void BindSnapshot();
    void SnapshotChanged();
    void UpdateMotion(float DeltaTime);
    void ResetTouchInput();
    bool CanTouchSteer() const;
    bool RefreshStamp(const APaxSectorSurvivalGameState& State,const APaxSectorSurvivalPlayerController& ShopController);
    void ReturnToTitle();
    void SetMenuOpen(bool bOpen);
    void RefreshMenu();
    bool UpdateTouch(const FGeometry& Geometry,const FPointerEvent& Event);
};
