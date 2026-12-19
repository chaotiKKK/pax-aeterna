#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PaxHoloSystemWidget.generated.h"

class UPaxCampaignSubsystem;
class APaxGalaxyMapActor;
class UPaxOrbitCameraComponent;
class APaxCampaignVisualsActor;
class APaxHoloTableActor;
class UCanvasPanel;
class UBorder;
class UTextBlock;
class UHorizontalBox;
class UCheckBox;
class UPaxShellActionButton;

DECLARE_MULTICAST_DELEGATE_OneParam(FPaxHoloCameraPreset,int32);
DECLARE_MULTICAST_DELEGATE_OneParam(FPaxHoloPlanetFocus,int32);
DECLARE_MULTICAST_DELEGATE_OneParam(FPaxHoloPlanetBuild,int32);
DECLARE_MULTICAST_DELEGATE_FourParams(FPaxHoloLayersChanged,bool,bool,bool,bool);

struct FPaxHoloPlanetDetails
{
    int32 PlanetId=0,TypeId=0,OwnerEmpireId=-1,Population=0,Defense=0,MaxDefense=0;
    bool bKnown=false;
    FString Title,Text;
};

/** Native system instruments; the transparent middle remains available to RTS input. */
UCLASS()
class PAXGAME_API UPaxHoloSystemWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry& Geometry,float DeltaSeconds) override;
    virtual void NativeDestruct() override;
    void SetContext(UPaxCampaignSubsystem* Session,APaxGalaxyMapActor* GalaxyMap,
        UPaxOrbitCameraComponent* Camera,APaxCampaignVisualsActor* ShipVisuals);
    void SetWorldOverlay(APaxHoloTableActor* Overlay);
    void SelectStar(bool bSelected);
    bool IsStarSelected() const {return bStarSelected;}
    void Refresh();
    void ApplyTheme();
    bool IsActiveSystem() const;
    int32 GetContextSystemId() const;
    bool IsPointerOverControls(const FVector2D& AbsolutePosition) const;
    /** Viewport-pixel target for the same visible name card drawn by this HUD. */
    int32 PickShipCallout(const FVector2D& ScreenPosition) const;
    int32 PickPlanetCallout(const FVector2D& ScreenPosition) const;
    int32 GetDetailPlanetId() const;
    bool GetPlanetDetails(int32 PlanetId,FPaxHoloPlanetDetails& Out) const;
    TArray<int32> GetVisiblePlanetLabelIds() const;
#if WITH_DEV_AUTOMATION_TESTS
    TArray<FBox2D> GetVisibleCompactCalloutBounds() const;
    TArray<FString> GetVisibleCalloutTexts() const;
#endif
    FPaxHoloCameraPreset OnCameraPreset;
    FPaxHoloPlanetFocus OnPlanetFocus;
    FPaxHoloPlanetBuild OnPlanetBuild;
    FPaxHoloLayersChanged OnLayersChanged;
protected:
    virtual int32 NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& CullingRect,
        FSlateWindowElementList& Elements,int32 LayerId,const FWidgetStyle& Style,bool bParentEnabled) const override;
private:
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<APaxGalaxyMapActor> Map;
    UPROPERTY() TObjectPtr<UPaxOrbitCameraComponent> Orbit;
    UPROPERTY() TObjectPtr<APaxCampaignVisualsActor> Visuals;
    UPROPERTY() TObjectPtr<APaxHoloTableActor> WorldOverlay;
    UPROPERTY() TObjectPtr<UCanvasPanel> Instruments;
    UPROPERTY() TObjectPtr<UBorder> StarInspector;
    UPROPERTY() TObjectPtr<UTextBlock> StarName;
    UPROPERTY() TObjectPtr<UTextBlock> StarFacts;
    UPROPERTY() TObjectPtr<UTextBlock> ScaleLabel;
    UPROPERTY() TObjectPtr<UBorder> LayerMenuPanel;
    UPROPERTY() TObjectPtr<UHorizontalBox> PlanetRow;
    UPROPERTY() TArray<TObjectPtr<UBorder>> Panels;
    UPROPERTY() TArray<TObjectPtr<UCheckBox>> LayerControls;
    UPROPERTY() TArray<TObjectPtr<UPaxShellActionButton>> CameraButtons;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> PlanetBuildAction;
    bool bStarSelected=false;
    bool bLayerMenuOpen=false;
    bool bCampaignBound=false;
    bool bLayers[4]={true,true,false,true};
    int32 CurrentSystemId=0,ActivePreset=2;
    uint64 LastStructure=0,LastTick=MAX_uint64;
    int32 LastScaleSystemId=0;
    uint64 LastScaleGeneration=MAX_uint64;
    struct FCallout
    {
        FVector2D Anchor,Position,Size;
        FString Title,Detail;
        int32 PlanetId=0;
        bool bCompact=false;
        FLinearColor Mark=FLinearColor::White;
        uint64 Key=0;
        int32 Placement=0;
        int32 ShipId=0;
    };
    TArray<FCallout> Callouts;
    TArray<FCallout> PreviousCallouts;
    void BuildInstruments();
    void RebuildPlanetButtons();
    void RefreshContext(bool bCheckPlanetStructure);
    void RefreshFacts();
    void HandleCampaignReplaced();
    void HandleAction(UPaxShellActionButton* Control);
    void SetLayer(int32 Index,bool bEnabled);
    void UpdateCallouts(const FGeometry& Geometry);
    UTextBlock* Label(const FString& Value,int32 Size=14,bool bSecondary=false);
    UBorder* Panel();
    UPaxShellActionButton* Action(const FString& Value,FName Kind,int32 Id,FName WidgetName);
    UFUNCTION() void ChangeOrbits(bool bEnabled);
    UFUNCTION() void ChangeResources(bool bEnabled);
    UFUNCTION() void ChangeSensors(bool bEnabled);
    UFUNCTION() void ChangeVectors(bool bEnabled);
};
