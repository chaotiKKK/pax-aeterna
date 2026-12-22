#include "PaxCampaignGoal.h"

#include "PaxUiTheme.h"

FPaxCampaignGoalProgress FPaxCampaignGoalTracker::Evaluate(const FPaxCampaign& Domain, int32 EmpireId, EPaxCampaignGoal Goal)
{
    return Domain.EvaluateGoalProgress(EmpireId, Goal);
}

FPaxCampaignGoalProgress FPaxCampaignGoalTracker::Current(const FPaxCampaign& Domain, int32 EmpireId)
{
    return Domain.GetGoalProgress(EmpireId);
}

int32 FPaxCampaignGoalTracker::WarningLevel(const FPaxCampaignGoalProgress& Progress)
{
    if (Progress.Goal == EPaxCampaignGoal::Free || Progress.bReached || Progress.Target <= 0 || Progress.Current <= 0) { return 0; }
    if (static_cast<int64>(Progress.Current) * 10 >= static_cast<int64>(Progress.Target) * 9) { return 2; }
    if (static_cast<int64>(Progress.Current) * 4 >= static_cast<int64>(Progress.Target) * 3) { return 1; }
    return 0;
}

FString FPaxCampaignGoalTracker::GoalName(EPaxCampaignGoal Goal)
{
    switch (Goal)
    {
    case EPaxCampaignGoal::Supremacy: return FPaxLocalization::Translate(TEXT("Vorherrschaft"));
    case EPaxCampaignGoal::Research: return FPaxLocalization::Translate(TEXT("Forschung"));
    case EPaxCampaignGoal::Economy: return FPaxLocalization::Translate(TEXT("Wirtschaft"));
    default: return FPaxLocalization::Translate(TEXT("Frei (Endlosspiel)"));
    }
}

FString FPaxCampaignGoalTracker::SummaryText(const FPaxCampaignGoalProgress& Progress)
{
    switch (Progress.Goal)
    {
    case EPaxCampaignGoal::Supremacy:
        return FPaxLocalization::Format(TEXT("%d/%d Systeme"), Progress.Current, Progress.Target);
    case EPaxCampaignGoal::Research:
        return FPaxLocalization::Format(TEXT("%d/%d Technologien"), Progress.Current, Progress.Target);
    case EPaxCampaignGoal::Economy:
        return FPaxLocalization::Format(TEXT("%lld/%lld Ressourcen"),
            static_cast<long long>(Progress.Current), static_cast<long long>(Progress.Target));
    default:
        return FString();
    }
}

FString FPaxCampaignGoalTracker::DetailText(const FPaxCampaignGoalProgress& Progress)
{
    if (Progress.Goal == EPaxCampaignGoal::Free) { return GoalName(Progress.Goal); }
    return GoalName(Progress.Goal) + TEXT(": ") + SummaryText(Progress);
}

FString FPaxCampaignGoalTracker::Headline(const FPaxCampaignGoalProgress& Progress, bool bOpponent)
{
    FString Result = FPaxLocalization::Translate(bOpponent ? TEXT("Gegnerisches Partieziel · ") : TEXT("Partieziel · ")) + DetailText(Progress);
    if (Progress.bReached)
    {
        Result += FPaxLocalization::Translate(TEXT(" · erreicht"));
    }
    else
    {
        Result += WarningSuffix(WarningLevel(Progress));
    }
    return Result;
}

FString FPaxCampaignGoalTracker::WarningSuffix(int32 Level)
{
    if (Level >= 2) { return TEXT(" · ") + FPaxLocalization::Translate(TEXT("Kurz vor dem Ziel")); }
    if (Level == 1) { return TEXT(" · ") + FPaxLocalization::Translate(TEXT("Fast erreicht")); }
    return FString();
}

FString FPaxCampaignGoalTracker::RivalStatusText(const FPaxCampaignGoalProgress& Progress, const FString& RivalName)
{
    return FPaxLocalization::Format(TEXT("Rivale (%s): %s"), *RivalName, *SummaryText(Progress))
        + WarningSuffix(WarningLevel(Progress));
}

FString FPaxCampaignGoalTracker::RivalWarningTitle(int32 Level)
{
    return Level >= 2 ? FPaxLocalization::Translate(TEXT("Gegnerisches Partieziel: Kurz vor dem Ziel"))
        : FPaxLocalization::Translate(TEXT("Gegnerisches Partieziel: Fast erreicht"));
}

FString FPaxCampaignGoalTracker::RivalWarningDetail(const FPaxCampaignGoalProgress& Progress, const FString& RivalName)
{
    return FPaxLocalization::Format(
        TEXT("%s · %s: %s (%d %%). Bei 100 %% gewinnt das gegnerische Reich."),
        *RivalName, *GoalName(Progress.Goal), *SummaryText(Progress),
        FMath::RoundToInt(Progress.Fraction() * 100.f));
}

FString FPaxCampaignGoalTracker::OpponentHeadline(const FPaxCampaignGoalProgress& Progress, const FString& OpponentName)
{
    return Headline(Progress, true) + TEXT(" – ") + OpponentName;
}

namespace
{
// One table keeps the full description and the short summary of every goal together.
struct FGoalCopy
{
    EPaxCampaignGoal Goal;
    const TCHAR* Description;
    const TCHAR* ShortDescription;
};
const FGoalCopy GoalCopies[] = {
    {EPaxCampaignGoal::Free, TEXT("Endlosspiel ohne Siegbedingung. Die Partie läuft weiter, bis eine Seite ausscheidet."), TEXT("Endlosspiel ohne Siegbedingung.")},
    {EPaxCampaignGoal::Supremacy, TEXT("Kontrolliere die Mehrheit aller Systeme."), TEXT("Mehrheit aller Systeme erringen.")},
    {EPaxCampaignGoal::Research, TEXT("Schließe 48 Technologien ab."), TEXT("48 Technologien abschließen.")},
    {EPaxCampaignGoal::Economy, TEXT("Horte 4000 Ressourcen (Energie, Legierungen, Credits)."), TEXT("4000 Ressourcen horten.")},
};
const FGoalCopy& CopyFor(EPaxCampaignGoal Goal)
{
    for (const FGoalCopy& Copy : GoalCopies) { if (Copy.Goal == Goal) { return Copy; } }
    return GoalCopies[0];
}
}

FString FPaxCampaignGoalTracker::Description(EPaxCampaignGoal Goal)
{
    return FPaxLocalization::Translate(FString(CopyFor(Goal).Description));
}

FString FPaxCampaignGoalTracker::ShortDescription(EPaxCampaignGoal Goal)
{
    return FPaxLocalization::Translate(FString(CopyFor(Goal).ShortDescription));
}
