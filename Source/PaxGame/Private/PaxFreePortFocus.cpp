#include "PaxGalaxyPlayerController.h"

#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGameAudioSubsystem.h"

bool APaxGalaxyPlayerController::FocusFreePortCorridor(int32 SystemId)
{
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain || !MapActor || !AppShell) { return false; }
    const auto Port = Domain->GetFreePort();
    if (Port.SystemId <= 0 || Port.SystemId != SystemId)
    {
        CampaignOrderFeedback(TEXT("Dieser Freihafen ist nicht aktiv."));
        return false;
    }
    AppShell->ShowScreen(EPaxAppScreen::Galaxy);
    MapActor->SetFrontierFocus({}, false);
    MapActor->SetFreePortFocus({Port.SystemId, Port.HomeSystemId}, true);
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifySelection(); }
    const auto* System = Domain->FindSystem(Port.SystemId);
    const auto* Home = Domain->FindSystem(Port.HomeSystemId);
    CampaignOrderFeedback(FString::Printf(TEXT("Freihafen-Korridor: %s · Verbindung zur Heimat %s."),
        System ? UTF8_TO_TCHAR(System->Name.c_str()) : TEXT("Hafen"),
        Home ? UTF8_TO_TCHAR(Home->Name.c_str()) : TEXT("Heimat")));
    return true;
}
