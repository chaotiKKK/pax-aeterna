#include "PaxGalaxyPlayerController.h"
#include "PaxUiTheme.h"

#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGameAudioSubsystem.h"

bool APaxGalaxyPlayerController::FocusAiBorder(int32 EmpireId)
{
    auto* Session = CampaignSession();
    const auto* Domain = Session && Session->HasActiveGame() ? Session->GetCampaign() : nullptr;
    if (!Domain || !MapActor || !AppShell)
    {
        return false;
    }
    const FPaxAiBorderReport Report = Domain->GetAiBorderReport(EmpireId);
    if (Report.BorderSystemId <= 0 || Report.TargetSystemId <= 0)
    {
        CampaignOrderFeedback(TEXT("Diese KI hat noch keine Grenze zu einem feindlichen Reich."));
        return false;
    }
    AppShell->ShowScreen(EPaxAppScreen::Galaxy);
    MapActor->SetAiBorderFocus({Report.BorderSystemId, Report.TargetSystemId}, true);
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifySelection(); }
    CampaignOrderFeedback(FPaxLocalization::Format(TEXT("Grenzlage: %s bereitet einen Vorstoß gegen %s vor."),
        *FString::Printf(TEXT("System %d"), Report.BorderSystemId), *FString::Printf(TEXT("System %d"), Report.TargetSystemId)));
    return true;
}
