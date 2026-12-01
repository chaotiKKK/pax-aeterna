#include "PaxGamepadSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Haptics/HapticFeedbackEffect_Curve.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Input/Events.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGameUserSettings.h"
#include "PaxLocalCoopSubsystem.h"
#include "PaxSectorSurvivalPlayerController.h"

namespace
{
constexpr double StickDeadZone = .24;

FVector2D ShapeStick(const FVector2D& Raw)
{
    const double Length = Raw.Size();
    if (Length <= StickDeadZone) { return FVector2D::ZeroVector; }
    const double Magnitude = FMath::Clamp((Length - StickDeadZone) / (1. - StickDeadZone), 0., 1.);
    return Raw * (Magnitude / Length);
}
}

void UPaxGamepadSubsystem::FSeat::ClearInput()
{
    RawMove = RawAim = FVector2D::ZeroVector;
    Held.Reset();
    LeftTrigger = RightTrigger = 0.f;
}

int32 UPaxGamepadSubsystem::FindSeat(FInputDeviceId Device) const
{
    if (!Device.IsValid()) { return 0; }
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Seats); ++Index)
    {
        if (Seats[Index].Device == Device) { return Index + 1; }
    }
    return 0;
}

int32 UPaxGamepadSubsystem::ClaimSeat(FInputDeviceId Device)
{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Seats); ++Index)
    {
        auto& Seat = Seats[Index];
        if (!Seat.Device.IsValid() || !Seat.bConnected)
        {
            Seat.ClearInput();
            if(Seat.Device!=Device)Seat.Hardware=FPaxGamepadHardwareObservation();
            Seat.Device = Device;
            Seat.bConnected = true;
            return Index + 1;
        }
    }
    return 0;
}

int32 UPaxGamepadSubsystem::RouteButtonEvent(const FKeyEvent& Event, bool bPressed)
{
    const FKey Key = Event.GetKey();
    const FInputDeviceId Device = Event.GetInputDeviceId();
    if (!bApplicationActive || !Device.IsValid() || !Key.IsGamepadKey()) { return 0; }
    int32 SeatNumber = FindSeat(Device);
    if (!SeatNumber && bPressed && !Event.IsRepeat()) { SeatNumber = ClaimSeat(Device); }
    if (!SeatNumber) { return 0; }
    auto& Seat = Seats[SeatNumber - 1];
    if (!Seat.bConnected || (bPressed && Event.IsRepeat() && !Seat.Held.Contains(Key))) { return 0; }

    if (bPressed)
    {
        if (!Event.IsRepeat())
        {
            if (Seat.Held.Contains(Key)) { return 0; }
            Seat.Held.Add(Key);
            ActiveMenuSeat = SeatNumber;
            if (Cast<APaxSectorSurvivalPlayerController>(PrimaryController()))
            {
                if (auto* Coop=GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>()) { Coop->SetActiveMenuSeat(SeatNumber); }
            }
        }
    }
    else if (Seat.Held.Remove(Key) == 0)
    {
        return 0;
    }
    return SeatNumber;
}

int32 UPaxGamepadSubsystem::RouteAnalogEvent(const FAnalogInputEvent& Event)
{
    const FKey Key = Event.GetKey();
    const bool bMovement = Key == EKeys::Gamepad_LeftX || Key == EKeys::Gamepad_LeftY;
    const bool bAim = Key == EKeys::Gamepad_RightX || Key == EKeys::Gamepad_RightY;
    const bool bTrigger = Key == EKeys::Gamepad_LeftTriggerAxis || Key == EKeys::Gamepad_RightTriggerAxis;
    const FInputDeviceId Device = Event.GetInputDeviceId();
    const float RawValue = Event.GetAnalogValue();
    if (!bApplicationActive || !Device.IsValid() || !FMath::IsFinite(RawValue) || (!bMovement && !bAim && !bTrigger)) { return 0; }

    int32 SeatNumber = FindSeat(Device);
    if (!SeatNumber && FMath::Abs(RawValue) > StickDeadZone) { SeatNumber = ClaimSeat(Device); }
    if (!SeatNumber || !Seats[SeatNumber - 1].bConnected) { return 0; }
    auto& Seat = Seats[SeatNumber - 1];
    const float Value = FMath::Clamp(RawValue, -1.f, 1.f);
    if (Key == EKeys::Gamepad_LeftX) { Seat.RawMove.X = Value; }
    else if (Key == EKeys::Gamepad_LeftY) { Seat.RawMove.Y = Value; }
    else if (Key == EKeys::Gamepad_RightX) { Seat.RawAim.X = Value; }
    else if (Key == EKeys::Gamepad_RightY) { Seat.RawAim.Y = Value; }
    else if (Key == EKeys::Gamepad_LeftTriggerAxis) { Seat.LeftTrigger = FMath::Max(0.f, Value); }
    else { Seat.RightTrigger = FMath::Max(0.f, Value); }
    return SeatNumber;
}

void UPaxGamepadSubsystem::HandleDeviceConnection(EInputDeviceConnectionState State, FPlatformUserId, FInputDeviceId Device)
{
    const int32 SeatNumber = FindSeat(Device);
    if (!SeatNumber) { return; }
    auto& Seat = Seats[SeatNumber - 1];
    Seat.ClearInput();
    Seat.bConnected = State == EInputDeviceConnectionState::Connected;
    if (!Seat.bConnected)
    {
        CancelSlateAccept(SeatNumber);
        if (auto* Campaign = Cast<APaxGalaxyPlayerController>(PrimaryController())) { Campaign->ReleaseGamepadSeat(SeatNumber); }
        if (ActiveMenuSeat == SeatNumber && GetSeatInput(3 - SeatNumber).bConnected)
        {
            ActiveMenuSeat = 3 - SeatNumber;
            if (Cast<APaxSectorSurvivalPlayerController>(PrimaryController()))
            {
                if (auto* Coop=GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>()) { Coop->SetActiveMenuSeat(ActiveMenuSeat); }
            }
        }
        PublishSurvivalInput();
    }
}

void UPaxGamepadSubsystem::HandleApplicationActivationChanged(bool bActive)
{
    bApplicationActive = bActive;
    if (bActive) { return; }
    for (auto& Seat : Seats) { Seat.ClearInput(); }
    CancelSlateAccept();
    if (auto* Campaign = Cast<APaxGalaxyPlayerController>(PrimaryController())) { Campaign->ReleaseGamepadSeat(0); }
    PublishSurvivalInput();
}

FPaxGamepadInput UPaxGamepadSubsystem::GetSeatInput(int32 SeatNumber) const
{
    FPaxGamepadInput Result;
    if (SeatNumber < 1 || SeatNumber > UE_ARRAY_COUNT(Seats)) { return Result; }
    const auto& Seat = Seats[SeatNumber - 1];
    Result.bConnected = Seat.bConnected;
    if (!Result.bConnected || !bApplicationActive) { return Result; }
    Result.Move = ShapeStick(Seat.RawMove);
    Result.Aim = ShapeStick(Seat.RawAim);
    Result.bManualAim = !Result.Aim.IsNearlyZero();
    Result.LeftTrigger = Seat.LeftTrigger;
    Result.RightTrigger = Seat.RightTrigger;
    return Result;
}

FPaxGamepadHardwareObservation UPaxGamepadSubsystem::GetHardwareObservation(int32 Seat) const
{return Seat>=1&&Seat<=UE_ARRAY_COUNT(Seats)?Seats[Seat-1].Hardware:FPaxGamepadHardwareObservation();}

bool UPaxGamepadSubsystem::IsHeld(int32 SeatNumber, FKey Key) const
{
    return bApplicationActive && SeatNumber >= 1 && SeatNumber <= UE_ARRAY_COUNT(Seats)
        && Seats[SeatNumber - 1].bConnected && Seats[SeatNumber - 1].Held.Contains(Key);
}

int32 UPaxGamepadSubsystem::GetAssignedSeatCount() const
{
    int32 Count = 0;
    for (const auto& Seat : Seats) { if (Seat.Device.IsValid()) { ++Count; } }
    return Count;
}

int32 UPaxGamepadSubsystem::GetConnectedSeatCount() const
{
    int32 Count = 0;
    for (const auto& Seat : Seats) { if (Seat.bConnected) { ++Count; } }
    return Count;
}

APlayerController* UPaxGamepadSubsystem::PrimaryController() const
{
    const auto* Instance = GetGameInstance();
    return Instance ? Instance->GetFirstLocalPlayerController() : nullptr;
}

bool UPaxGamepadSubsystem::OwnsActiveViewport() const
{
    const auto* Instance = GetGameInstance();
    return GEngine && GEngine->GameViewport && Instance && Instance->GetGameViewportClient() == GEngine->GameViewport;
}

UHapticFeedbackEffect_Curve* UPaxGamepadSubsystem::HapticEffect(PaxHaptics::EKind Kind)
{
    const int32 Index = static_cast<int32>(Kind);
    const int32 Count = static_cast<int32>(PaxHaptics::EKind::Count);
    if (HapticEffects.Num() < Count) { HapticEffects.SetNum(Count); }
    if (HapticEffects[Index]) { return HapticEffects[Index]; }

    // The curves are built from the same table the tests assert; no authored asset
    // can drift away from the runtime values.
    const PaxHaptics::FProfile Profile = PaxHaptics::Profile(Kind);
    auto* Effect = NewObject<UHapticFeedbackEffect_Curve>(this);
    FRichCurve* Amplitude = Effect->HapticDetails.Amplitude.GetRichCurve();
    Amplitude->Reset();
    Amplitude->AddKey(0.f, Profile.Intensity);
    Amplitude->AddKey(Profile.Duration, 0.f);
    FRichCurve* Frequency = Effect->HapticDetails.Frequency.GetRichCurve();
    Frequency->Reset();
    Frequency->AddKey(0.f, Profile.Frequency);
    Frequency->AddKey(Profile.Duration, Profile.Frequency);
    HapticEffects[Index] = Effect;
    return Effect;
}

void UPaxGamepadSubsystem::PlayHaptic(PaxHaptics::EKind Kind, float Scale)
{
    PlayDirectionalHaptic(Kind, 0.f, Scale);
}

void UPaxGamepadSubsystem::PlayDirectionalHaptic(PaxHaptics::EKind Kind, float Pan, float Scale)
{
    const UPaxGameUserSettings* Preferences = UPaxGameUserSettings::GetPaxSettings();
    const float Gain = Preferences ? Preferences->GetHapticGain() : 1.f;
    const bool bMono = Preferences && Preferences->GetHapticMono();
    const PaxHaptics::FChannelMix Mix = PaxHaptics::MixChannels(Pan, Scale, Gain, bMono);
    if (Mix.Left <= 0.f && Mix.Right <= 0.f) { return; }
    APlayerController* Player = PrimaryController();
    if (!Player) { return; }
    if (UHapticFeedbackEffect_Curve* Effect = HapticEffect(Kind))
    {
        if (Mix.Left > 0.f) { Player->PlayHapticEffect(Effect, EControllerHand::Left, Mix.Left, false); }
        if (Mix.Right > 0.f) { Player->PlayHapticEffect(Effect, EControllerHand::Right, Mix.Right, false); }
    }
}

void UPaxGamepadSubsystem::PublishSurvivalInput()
{
    auto* Primary = Cast<APaxSectorSurvivalPlayerController>(PrimaryController());
    if (!Primary) { return; }
    const auto* Coop = GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>();
    for (int32 Seat = 1; Seat <= UE_ARRAY_COUNT(Seats); ++Seat)
    {
        auto* Controller = Seat == 1 ? Primary : Coop ? Coop->GetSeatController(Seat) : nullptr;
        if (!Controller || !Controller->IsLocalController()) { continue; }
        const auto Input = GetSeatInput(Seat);
        if (bApplicationActive && Input.bConnected)
        {
            Controller->SetControllerDeviceInput(FVector2D(Input.Move.Y,Input.Move.X),
                FVector2D(Input.Aim.Y,Input.Aim.X),Input.bManualAim);
        }
        else { Controller->ReleaseControllerDeviceInput(); }
    }
}

class FPaxGamepadInputProcessor final : public IInputProcessor
{
public:
    explicit FPaxGamepadInputProcessor(UPaxGamepadSubsystem* InOwner) : Owner(InOwner) {}

    virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
    {
        if (auto* Input = Owner.Get(); Input && Input->OwnsActiveViewport()) { Input->PublishSurvivalInput(); }
    }
    virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override
    {
        return HandleButton(App,Event,true);
    }
    virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event) override
    {
        return HandleButton(App,Event,false);
    }
    virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event) override
    {
        auto* Input = Owner.Get();
        if (bForwarding || !Input || !Input->OwnsActiveViewport() || !Event.GetKey().IsGamepadKey()) { return false; }
        const int32 Seat = Input->RouteAnalogEvent(Event);
        if (!Seat) { return true; }
        auto& Observation=Input->Seats[Seat-1].Hardware;
        Observation.DeviceId=Event.GetInputDeviceId().GetId();++Observation.AxisEvents;Observation.LastAxis=Event.GetKey().GetFName();
        if((Event.GetKey()==EKeys::Gamepad_LeftX||Event.GetKey()==EKeys::Gamepad_LeftY)&&FMath::Abs(Event.GetAnalogValue())>=.35f)++Observation.MoveAxisEvents;
        APlayerController* PC = Input->PrimaryController();
        if (auto* Campaign = Cast<APaxGalaxyPlayerController>(PC))
        {
            if (Campaign->HandleGamepadAxis(Event.GetKey(), Input->GetSeatInput(Seat), Seat)) { return true; }
        }
        else if (const auto* Survival = Cast<APaxSectorSurvivalPlayerController>(PC))
        {
            const auto* Coop = Input->GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>();
            const auto* Guest = Coop ? Coop->GetSeatController(2) : nullptr;
            if (Survival->CanSendSurvivalInput() || (Guest && Guest->CanSendSurvivalInput())) { return true; }
        }
        if (Event.GetKey()!=EKeys::Gamepad_LeftX && Event.GetKey()!=EKeys::Gamepad_LeftY) { return true; }
        const int32 SlateUser = PrimarySlateUser(App,PC);
        if (static_cast<int32>(Event.GetUserIndex())==SlateUser) { return false; }
        const FAnalogInputEvent Forward(Event.GetKey(),Event.GetModifierKeys(),Event.GetInputDeviceId(),
            Event.IsRepeat(),Event.GetCharacter(),Event.GetKeyCode(),Event.GetAnalogValue(),TOptional<int32>(SlateUser));
        TGuardValue<bool> Guard(bForwarding,true);
        App.ProcessAnalogInputEvent(Forward);
        return true;
    }
    virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override
    {
        auto* Input = Owner.Get();
        if (Input && Input->OwnsActiveViewport() && !Event.IsTouchEvent() && Event.GetCursorDelta().SizeSquared() > 4.)
        {
            if (auto* Campaign = Cast<APaxGalaxyPlayerController>(Input->PrimaryController())) { Campaign->ReleaseGamepadSeat(0); }
        }
        return false;
    }
    virtual const TCHAR* GetDebugName() const override { return TEXT("PaxGamepadInput"); }

    void CancelAccept(FSlateApplication& App,const APlayerController* PC,int32 Seat)
    {
        if (!SlateAcceptSeat || (Seat && Seat!=SlateAcceptSeat)) { return; }
        SlateAcceptSeat=0;
        const int32 User=PrimarySlateUser(App,PC);
        const auto Previous=App.GetUserFocusedWidget(User);
        App.ClearUserFocus(User); // focus loss cancels the outstanding SButton press
        if (Previous) { App.SetUserFocus(User,Previous); }
    }

private:
    static int32 PrimarySlateUser(FSlateApplication& App,const APlayerController* PC)
    {
        const auto* Player = PC ? PC->GetLocalPlayer() : nullptr;
        const auto User = Player ? App.GetUserIndexForPlatformUser(Player->GetPlatformUserId()) : TOptional<int32>();
        return User.Get(0);
    }

    bool HandleButton(FSlateApplication& App,const FKeyEvent& Event,bool bPressed)
    {
        auto* Input = Owner.Get();
        if (bForwarding || !Input || !Input->OwnsActiveViewport() || !Event.GetKey().IsGamepadKey()) { return false; }
        APlayerController* PC=Input->PrimaryController();
        auto* Survival=Cast<APaxSectorSurvivalPlayerController>(PC);
        const auto* Coop=Survival?Input->GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>():nullptr;
        const int32 BeforeMenuSeat=Coop?Coop->GetActiveMenuSeat():1;
        const int32 Seat = Input->RouteButtonEvent(Event,bPressed);
        if (!Seat) { return true; }
        if(bPressed&&!Event.IsRepeat()&&Event.GetKey()==EKeys::Gamepad_FaceButton_Bottom)
        {auto& Observation=Input->Seats[Seat-1].Hardware;Observation.DeviceId=Event.GetInputDeviceId().GetId();++Observation.ButtonDownEvents;Observation.LastButton=Event.GetKey().GetFName();}
        if (auto* Campaign = Cast<APaxGalaxyPlayerController>(PC))
        {
            if (Campaign->HandleGamepadButton(Event,bPressed,Seat)) { return true; }
        }
        else if (Survival)
        {
            const FKey Key = Event.GetKey();
            const int32 AfterMenuSeat=Coop?Coop->GetActiveMenuSeat():1;
            if (BeforeMenuSeat!=AfterMenuSeat) { CancelAccept(App,PC,0); }
            if (Key==EKeys::Gamepad_FaceButton_Bottom &&
                (BeforeMenuSeat!=AfterMenuSeat || Seat!=AfterMenuSeat)) { return true; }
            if(Key==EKeys::Gamepad_LeftShoulder)
            {
                if(bPressed&&!Event.IsRepeat())Survival->HandleControllerAbility(Seat);
                return true;
            }
            if (Key==EKeys::Gamepad_Special_Right || Key==EKeys::Gamepad_FaceButton_Right)
            {
                if (bPressed && !Event.IsRepeat()) { Survival->HandleControllerMenuButton(Key==EKeys::Gamepad_FaceButton_Right); }
                return true;
            }
        }
        if (Event.GetKey()==EKeys::Gamepad_FaceButton_Bottom)
        {
            if (bPressed && !Event.IsRepeat())
            {
                if (SlateAcceptSeat!=Seat) { CancelAccept(App,PC,0); }
                SlateAcceptSeat=Seat;
            }
            else if (SlateAcceptSeat!=Seat) { return true; }
            if (!bPressed) { SlateAcceptSeat=0; }
        }
        const int32 SlateUser = PrimarySlateUser(App,PC);
        if (static_cast<int32>(Event.GetUserIndex())==SlateUser) { return false; }
        const FKeyEvent Forward(Event.GetKey(),Event.GetModifierKeys(),Event.GetInputDeviceId(),
            Event.IsRepeat(),Event.GetCharacter(),Event.GetKeyCode(),TOptional<int32>(SlateUser));
        TGuardValue<bool> Guard(bForwarding,true);
        if (bPressed) { App.ProcessKeyDownEvent(Forward); } else { App.ProcessKeyUpEvent(Forward); }
        return true;
    }

    TWeakObjectPtr<UPaxGamepadSubsystem> Owner;
    bool bForwarding = false;
    int32 SlateAcceptSeat = 0;
};

void UPaxGamepadSubsystem::CancelSlateAccept(int32 Seat)
{
    if (Processor && FSlateApplication::IsInitialized() && OwnsActiveViewport())
    {
        Processor->CancelAccept(FSlateApplication::Get(),PrimaryController(),Seat);
    }
}

void UPaxGamepadSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    InputConnectionHandle = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(
        this,&ThisClass::HandleDeviceConnection);
    RegisterSlateInput();
}

void UPaxGamepadSubsystem::Deinitialize()
{
    UnregisterSlateInput();
    IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(InputConnectionHandle);
    for (auto& Seat : Seats) { Seat = FSeat(); }
    Super::Deinitialize();
}

void UPaxGamepadSubsystem::RegisterSlateInput()
{
    if (Processor || !FSlateApplication::IsInitialized()) { return; }
    auto& App = FSlateApplication::Get();
    Processor = MakeShared<FPaxGamepadInputProcessor>(this);
    App.RegisterInputPreProcessor(Processor);
    ActivationHandle = App.OnApplicationActivationStateChanged().AddUObject(this,&ThisClass::HandleApplicationActivationChanged);
}

void UPaxGamepadSubsystem::UnregisterSlateInput()
{
    if (FSlateApplication::IsInitialized())
    {
        auto& App = FSlateApplication::Get();
        if (Processor) { App.UnregisterInputPreProcessor(Processor); }
        App.OnApplicationActivationStateChanged().Remove(ActivationHandle);
    }
    Processor.Reset();
}
