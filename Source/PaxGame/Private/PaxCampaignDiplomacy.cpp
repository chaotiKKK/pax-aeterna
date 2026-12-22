#include "PaxCampaignDiplomacy.h"
#include "PaxUiTheme.h"

namespace
{
    EPaxCampaignRelation LevelOf(EPaxCampaignDiplomacyReason Reason, bool& bAccepted)
    {
        bAccepted = true;
        switch (Reason)
        {
        case EPaxCampaignDiplomacyReason::ContactAccepted: return EPaxCampaignRelation::Contact;
        case EPaxCampaignDiplomacyReason::TradeAccepted: return EPaxCampaignRelation::Trade;
        case EPaxCampaignDiplomacyReason::AllianceAccepted: return EPaxCampaignRelation::Alliance;
        case EPaxCampaignDiplomacyReason::FederationAccepted: return EPaxCampaignRelation::Federation;
        default: break;
        }
        bAccepted = false;
        switch (Reason)
        {
        case EPaxCampaignDiplomacyReason::ContactDeclined: return EPaxCampaignRelation::Contact;
        case EPaxCampaignDiplomacyReason::TradeDeclined: return EPaxCampaignRelation::Trade;
        case EPaxCampaignDiplomacyReason::AllianceDeclined: return EPaxCampaignRelation::Alliance;
        case EPaxCampaignDiplomacyReason::FederationDeclined: return EPaxCampaignRelation::Federation;
        default: return EPaxCampaignRelation::War;
        }
    }
}

FString PaxDiplomacy::LevelName(EPaxCampaignRelation Level)
{
    switch (Level)
    {
    case EPaxCampaignRelation::Contact: return FPaxLocalization::Translate(TEXT("Kontakt"));
    case EPaxCampaignRelation::Trade: return FPaxLocalization::Translate(TEXT("Handelsvertrag"));
    case EPaxCampaignRelation::Alliance: return FPaxLocalization::Translate(TEXT("Bündnis"));
    case EPaxCampaignRelation::Federation: return FPaxLocalization::Translate(TEXT("Föderation"));
    default: return FPaxLocalization::Translate(TEXT("Krieg"));
    }
}

FString PaxDiplomacy::RuleSummary()
{
    return FPaxLocalization::Format(
        TEXT("Feste Regeln: Kontakt ab %d, Handelsvertrag ab %d, Bündnis ab %d, Föderation ab %d. Ablehnung %s, Krieg %s."),
        FPaxCampaign::DiplomacyContactThreshold, FPaxCampaign::DiplomacyTradeThreshold,
        FPaxCampaign::DiplomacyAllianceThreshold, FPaxCampaign::DiplomacyFederationThreshold,
        *DeltaText(FPaxCampaign::DiplomacyDeclineDelta), *DeltaText(FPaxCampaign::DiplomacyWarDelta));
}

FString PaxDiplomacy::DeltaText(int32 Delta)
{
    return Delta > 0 ? FString::Printf(TEXT("+%d"), Delta) : FString::Printf(TEXT("%d"), Delta);
}

FString PaxDiplomacy::ReasonText(EPaxCampaignDiplomacyReason Reason)
{
    switch (Reason)
    {
    case EPaxCampaignDiplomacyReason::ContactAccepted:
    case EPaxCampaignDiplomacyReason::TradeAccepted:
    case EPaxCampaignDiplomacyReason::AllianceAccepted:
    case EPaxCampaignDiplomacyReason::FederationAccepted:
    {
        bool bAccepted = false;
        return FPaxLocalization::Format(TEXT("%s angenommen"), *LevelName(LevelOf(Reason, bAccepted)));
    }
    case EPaxCampaignDiplomacyReason::ContactDeclined:
    case EPaxCampaignDiplomacyReason::TradeDeclined:
    case EPaxCampaignDiplomacyReason::AllianceDeclined:
    case EPaxCampaignDiplomacyReason::FederationDeclined:
    {
        bool bAccepted = false;
        const EPaxCampaignRelation Level = LevelOf(Reason, bAccepted);
        return FPaxLocalization::Format(TEXT("%s abgelehnt (nötig %d)"), *LevelName(Level), FPaxCampaign::DiplomacyThresholdFor(Level));
    }
    case EPaxCampaignDiplomacyReason::Gift: return FPaxLocalization::Translate(TEXT("Geschenk überbracht"));
    case EPaxCampaignDiplomacyReason::TradeDeal: return FPaxLocalization::Translate(TEXT("Handel abgeschlossen"));
    case EPaxCampaignDiplomacyReason::TechShare: return FPaxLocalization::Translate(TEXT("Technologie geteilt"));
    case EPaxCampaignDiplomacyReason::WarDeclared: return FPaxLocalization::Translate(TEXT("Krieg erklärt"));
    case EPaxCampaignDiplomacyReason::OfferAccepted: return FPaxLocalization::Translate(TEXT("Angebot angenommen"));
    default: return FPaxLocalization::Translate(TEXT("Noch keine diplomatische Änderung."));
    }
}

FString PaxDiplomacy::ResultSummary(const FPaxCampaignRelation& Relation)
{
    if (Relation.LastReason == EPaxCampaignDiplomacyReason::None) { return FPaxLocalization::Translate(TEXT("Noch keine diplomatische Änderung.")); }
    return FPaxLocalization::Format(TEXT("%s · %s"), *DeltaText(Relation.LastDelta), *ReasonText(Relation.LastReason));
}

FString PaxDiplomacy::ChangeText(const FPaxCampaignRelation& Relation)
{
    if (Relation.LastReason == EPaxCampaignDiplomacyReason::None) { return FPaxLocalization::Translate(TEXT("Noch keine diplomatische Änderung.")); }
    return FPaxLocalization::Format(TEXT("Letzte Änderung: %s"), *ResultSummary(Relation));
}

FString PaxDiplomacy::RelationText(const FString& RivalName, const FPaxCampaignRelation& Relation)
{
    return FPaxLocalization::Format(TEXT("%s · Beziehung: %d / 100 · %s"), *RivalName, Relation.Value, *LevelName(Relation.Level));
}
