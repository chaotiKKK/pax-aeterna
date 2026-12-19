#include "PaxGalaxyPlayerController.h"
#include "PaxUiTheme.h"
#include "PaxFleetInput.h"
#include "PaxCampaignSubsystem.h"
#include "PaxAppShellWidget.h"

void APaxGalaxyPlayerController::BindCampaignFleetInput(UInputComponent* Input)
{
    BoundInputCount+=PaxFleetInput::Bind(Input,FPaxFleetKeyRequest::CreateWeakLambda(this,
        [this](int32 Number,bool Assign){RequestCampaignFleetGroup(Number,Assign);}));
}

void APaxGalaxyPlayerController::RequestCampaignFleetGroup(int32 Number,bool Assign)
{
    if(Number<1 || Number>9 || !AllowsCampaignOrderInput() || HasEditableKeyboardFocus())return;
    auto* Session=CampaignSession();const auto* Domain=Session ? Session->GetCampaign():nullptr;
    if(!Domain)return;
    const int32 FleetOwner=Session->GetPlayerEmpireId();
    if(!Assign)
    {
        const auto* Fleet=Domain->GetFleet(FleetOwner,Number);
        if(!Fleet || Fleet->ShipIds.empty())
        {CampaignOrderFeedback(FPaxLocalization::Format(TEXT("Flotte %d ist noch nicht belegt. Mit Strg+%d zuweisen."),Number,Number));return;}
        TArray<int32> Ids;for(int32 ShipId:Fleet->ShipIds)Ids.Add(ShipId);
        SelectCampaignShips(Ids);
        if(AppShell)AppShell->SetSelectedFleetNumber(Number);
        CampaignOrderFeedback(FPaxLocalization::Format(TEXT("Flotte %d · %d Schiffe ausgewählt."),Number,SelectedCampaignShipIds.Num()));
        return;
    }
    if(SelectedCampaignShipIds.IsEmpty()) {CampaignOrderFeedback(TEXT("Zuerst eigene Schiffe auswählen, dann einer Flotte zuweisen."));return;}
    FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::FleetAssign;Command.EmpireId=FleetOwner;Command.DefinitionId=Number;
    for(int32 ShipId:SelectedCampaignShipIds)Command.ShipIds.push_back(ShipId);
    const auto Available=Domain->CanCommand(Command);
    if(!Available){CampaignOrderFeedback(UTF8_TO_TCHAR(Available.Message.c_str()));return;}
    const bool Accepted=Session->SubmitCommand(Command);
    if(Accepted && AppShell)AppShell->SetSelectedFleetNumber(Number);
    CampaignOrderFeedback(Accepted ? FPaxLocalization::Format(TEXT("Flotte %d zugewiesen · %d Schiffe."),Number,SelectedCampaignShipIds.Num()):Session->GetLastError());
}
