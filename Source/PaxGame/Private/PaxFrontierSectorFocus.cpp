#include "PaxGalaxyPlayerController.h"

#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGameAudioSubsystem.h"

bool APaxGalaxyPlayerController::FocusFrontierSector(int32 SystemId)
{
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain || !MapActor || !AppShell) { return false; }
    const auto Site = Domain->GetFrontierSector();
    if (Site.SystemId <= 0 || Site.SystemId != SystemId)
    {
        CampaignOrderFeedback(TEXT("Dieser Grenzsektor ist nicht aktiv."));
        return false;
    }
    AppShell->ShowScreen(EPaxAppScreen::Galaxy);
    MapActor->SetFrontierFocus({Site.SystemId, Site.HomeSystemId}, true);
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifySelection(); }
    const auto* System = Domain->FindSystem(Site.SystemId);
    const auto* Home = Domain->FindSystem(Site.HomeSystemId);
    CampaignOrderFeedback(FString::Printf(TEXT("Grenzsektor: %s · Verbindung zur Heimat %s."),
        System ? UTF8_TO_TCHAR(System->Name.c_str()) : TEXT("Sektor"),
        Home ? UTF8_TO_TCHAR(Home->Name.c_str()) : TEXT("Heimat")));
    return true;
}
