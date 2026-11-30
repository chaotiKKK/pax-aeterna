#pragma once
#include "FPaxCampaign.h"
#include "PaxUiTheme.h"

namespace PaxTacticalContacts
{
inline bool Visible(const FPaxCampaign& Domain,int32 Player,const FPaxCampaignShip& Target,int32 BattleId=0)
{
    if(Target.Hull<=0||Target.TransitTicks>0)return false;
    if(BattleId&&(Target.BattleId!=BattleId||Target.bRetreating))return false;
    if(Target.OwnerEmpireId==Player)return true;
    if(!BattleId&&(Target.bCloaked||Target.BattleId))return false;
    for(const auto& Observer:Domain.GetState().Ships)
    {
        if(Observer.OwnerEmpireId!=Player||Observer.Hull<=0||Observer.TransitTicks>0||Observer.bRetreating||Observer.SystemId!=Target.SystemId)continue;
        if(BattleId)
        {if(Observer.BattleId==BattleId&&Domain.CanDetectBattleShip(Observer,Target))return true;}
        else
        {
            const auto A=Domain.GetShipLocalPosition(Observer.Id),B=Domain.GetShipLocalPosition(Target.Id);
            const double Range=Domain.GetShipSensorRange(Observer.Id,Target.Id),X=A.X-B.X,Y=A.Y-B.Y;
            if(Range>0.&&X*X+Y*Y<=Range*Range)return true;
        }
    }
    return false;
}
inline FLinearColor Color(const FPaxCampaign& Domain,int32 Player,int32 Owner)
{
    if(Owner==Player)return FPaxUiTheme::Cyan();
    const auto Relation=Domain.GetRelation(Player,Owner);
    if(Relation==EPaxCampaignRelation::Alliance||Relation==EPaxCampaignRelation::Federation)return FPaxUiTheme::Ready();
    return Domain.IsHostile(Player,Owner)?FPaxUiTheme::Coral():FPaxUiTheme::Secondary();
}
}
