#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/EngineBaseTypes.h"
#include "PaxSectorSurvivalMenuWidget.generated.h"
class UComboBoxString;
class UEditableTextBox;
class UTextBlock;
class UPaxShellActionButton;
UCLASS()
class PAXGAME_API UPaxSectorSurvivalMenuWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    FSimpleDelegate OnClose;
    static bool IsValidLanAddress(const FString& Address);
private:
    UPROPERTY() TObjectPtr<UComboBoxString> RaceChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> RoleChoice;
    UPROPERTY() TObjectPtr<UComboBoxString> GuestChoice;
    UPROPERTY() TObjectPtr<UEditableTextBox> Seed;
    UPROPERTY() TObjectPtr<UEditableTextBox> Address;
    UPROPERTY() TObjectPtr<UTextBlock> Description;
    UPROPERTY() TObjectPtr<UTextBlock> HullValue;
    UPROPERTY() TObjectPtr<UTextBlock> ShieldValue;
    UPROPERTY() TObjectPtr<UTextBlock> SpeedValue;
    UPROPERTY() TObjectPtr<UTextBlock> Feedback;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> Solo;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> Host;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> Couch;
    UPROPERTY() TObjectPtr<UPaxShellActionButton> Join;
    TArray<int32> VisibleArchetypes;
    TArray<int32> GuestArchetypes;
    bool bPopulating=false;
    bool bJoining=false;
    FDelegateHandle NetworkFailureHandle,TravelFailureHandle;
    int32 Selected=1;
    int32 GuestSelected=11;
    UFUNCTION() void RaceChanged(FString Value,ESelectInfo::Type Selection);
    UFUNCTION() void RoleChanged(FString Value,ESelectInfo::Type Selection);
    UFUNCTION() void GuestChanged(FString Value,ESelectInfo::Type Selection);
    UFUNCTION() UWidget* MakeChoiceLabel(FString Value);
    void PopulateRoles();
    void RefreshSelection();
    void Activate(UPaxShellActionButton* Button);
    void NetworkFailed(UWorld* World,UNetDriver* Driver,ENetworkFailure::Type Type,const FString& Error);
    void TravelFailed(UWorld* World,ETravelFailure::Type Type,const FString& Error);
};
