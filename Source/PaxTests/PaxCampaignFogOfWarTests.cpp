#include "Misc/AutomationTest.h"
#include "FPaxCampaign.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignFogOfWarTest,"Pax.Campaign.Intelligence.FogOfWar",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignFogOfWarTest::RunTest(const FString&)
{
    FPaxCampaign Domain;
    FPaxCampaignSetup Setup;
    Setup.Seed=8217;
    Setup.SystemCount=8;
    if(!TestTrue(TEXT("A new campaign starts with fog of war"),Domain.NewGame(Setup).Ok()))return false;

    TestTrue(TEXT("The player home system is discovered"),Domain.IsSystemDiscovered(0,1));
    TestFalse(TEXT("The AI home system starts hidden from the player"),Domain.IsSystemDiscovered(0,8));
    TestTrue(TEXT("The AI knows its own home system"),Domain.IsSystemDiscovered(1,8));
    TestFalse(TEXT("A neutral system starts undiscovered"),Domain.IsSystemDiscovered(0,4));

    const FPaxCampaignShip& Observer=Domain.GetState().Ships[0];
    FPaxCampaignShip Contact=Domain.GetState().Ships[2];
    Contact.Id=100000;
    Contact.OwnerEmpireId=1;
    Contact.SystemId=1;
    Contact.TransitTicks=0;
    Contact.BattleId=0;
    const FPaxCampaignPoint ObserverPosition=Domain.GetShipLocalPosition(Observer.Id);
    Contact.LocalX=FMath::RoundToInt(ObserverPosition.X+100.);
    Contact.LocalY=FMath::RoundToInt(ObserverPosition.Y);
    TestTrue(TEXT("An enemy ship inside an own fleet sensor radius is detected"),Domain.CanDetectGalaxyShip(0,Contact));
    Contact.LocalX=FMath::RoundToInt(ObserverPosition.X+12000.);
    TestFalse(TEXT("An enemy beyond the sensor radius remains hidden"),Domain.CanDetectGalaxyShip(0,Contact));
    Contact.LocalX=FMath::RoundToInt(ObserverPosition.X+100.);
    Contact.TransitTicks=1;
    TestFalse(TEXT("An enemy in hyperspace is not shown as a live contact"),Domain.CanDetectGalaxyShip(0,Contact));

    Contact=Domain.GetState().Ships[2];
    Contact.SystemId=8;
    TestFalse(TEXT("An enemy in an unexplored system remains hidden"),Domain.CanDetectGalaxyShip(0,Contact));

    const auto Move=Domain.DoMove(0,Observer.Id,2);
    if(!TestTrue(TEXT("The player can scout an unknown system"),Move.Ok()))return false;
    const uint32 TravelTicks=static_cast<uint32>(Domain.GetState().Ships[0].TransitTicks);
    Domain.AdvanceTicks(TravelTicks);
    TestTrue(TEXT("Arriving ships permanently reveal their destination"),Domain.IsSystemDiscovered(0,2));

    FPaxCampaign Restored;
    TestTrue(TEXT("The explored map serializes"),FPaxCampaign::Deserialize(Domain.Serialize(),Restored).Ok());
    TestTrue(TEXT("Explored systems survive save and reload"),Restored.IsSystemDiscovered(0,2));
    TestFalse(TEXT("Unexplored enemy territory stays hidden after reload"),Restored.IsSystemDiscovered(0,8));
    return true;
}
