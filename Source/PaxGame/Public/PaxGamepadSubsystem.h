#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PaxHaptics.h"
#include "PaxGamepadSubsystem.generated.h"

class APlayerController;
class UHapticFeedbackEffect_Curve;
class FPaxGamepadInputProcessor;
struct FKeyEvent;
struct FAnalogInputEvent;

/** Stick values in controller coordinates: +X right and +Y up. */
struct FPaxGamepadInput
{
    FVector2D Move = FVector2D::ZeroVector;
    FVector2D Aim = FVector2D::ZeroVector;
    float LeftTrigger = 0.f;
    float RightTrigger = 0.f;
    bool bManualAim = false;
    bool bConnected = false;
};

/** Observations of accepted real Slate preprocessor events, never Route* fixtures. */
struct FPaxGamepadHardwareObservation
{
    int32 DeviceId=-1;
    uint64 AxisEvents=0,MoveAxisEvents=0,ButtonDownEvents=0;
    FName LastAxis,LastButton;
};

/** Routes distinct physical device IDs to this game instance's two local seats. */
UCLASS()
class PAXGAME_API UPaxGamepadSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    /** One-based seat, or zero when the incoming device/key has no local route. */
    int32 RouteAnalogEvent(const FAnalogInputEvent& Event);
    int32 RouteButtonEvent(const FKeyEvent& Event, bool bPressed);
    void HandleDeviceConnection(EInputDeviceConnectionState State, FPlatformUserId User, FInputDeviceId Device);
    void HandleApplicationActivationChanged(bool bActive);

    FPaxGamepadInput GetSeatInput(int32 Seat) const;
    bool IsHeld(int32 Seat, FKey Key) const;
    int32 GetActiveMenuSeat() const { return ActiveMenuSeat; }
    int32 GetAssignedSeatCount() const;
    int32 GetConnectedSeatCount() const;
    FPaxGamepadHardwareObservation GetHardwareObservation(int32 Seat) const;
    bool IsApplicationActiveForInput() const { return bApplicationActive; }
    bool HasActiveGameViewport() const { return OwnsActiveViewport(); }
    void PublishSurvivalInput();

    /** Plays one pad sting from the shared table; silent when no controller is routed. */
    void PlayHaptic(PaxHaptics::EKind Kind, float Scale = 1.f);
    /** Pan is -1 left, +1 right; mono and the comfort gain are applied here. */
    void PlayDirectionalHaptic(PaxHaptics::EKind Kind, float Pan, float Scale = 1.f);

private:
    friend class FPaxGamepadInputProcessor;
    struct FSeat
    {
        FInputDeviceId Device = INPUTDEVICEID_NONE;
        FVector2D RawMove = FVector2D::ZeroVector;
        FVector2D RawAim = FVector2D::ZeroVector;
        TSet<FKey> Held;
        float LeftTrigger = 0.f;
        float RightTrigger = 0.f;
        bool bConnected = false;
        FPaxGamepadHardwareObservation Hardware;
        void ClearInput();
    };

    int32 FindSeat(FInputDeviceId Device) const;
    int32 ClaimSeat(FInputDeviceId Device);
    bool OwnsActiveViewport() const;
    APlayerController* PrimaryController() const;
    void RegisterSlateInput();
    void UnregisterSlateInput();
    void CancelSlateAccept(int32 Seat = 0);

    UHapticFeedbackEffect_Curve* HapticEffect(PaxHaptics::EKind Kind);

    FSeat Seats[2];
    UPROPERTY(Transient) TArray<TObjectPtr<UHapticFeedbackEffect_Curve>> HapticEffects;
    int32 ActiveMenuSeat = 1;
    bool bApplicationActive = true;
    FDelegateHandle InputConnectionHandle;
    FDelegateHandle ActivationHandle;
    TSharedPtr<FPaxGamepadInputProcessor> Processor;
};
