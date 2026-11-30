#include "Misc/AutomationTest.h"

#include "Input/Events.h"
#include "Input/Reply.h"
#include "Layout/Geometry.h"
#include "PaxResearchGraphWidget.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchTouchNavigationTest, "Pax.Campaign.UI.ResearchTouchNavigation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchTouchNavigationTest::RunTest(const FString&)
{
    const auto Layout = FPaxResearchViewModel::BuildGraph(FPaxResearchCatalog::Technologies(), FPaxResearchCatalog::Lines());
    int32 Project = 0;
    for (const auto& Node : Layout.Nodes)
    {
        // Use an interior card so the viewport bounds do not change the zoom anchor.
        if (Node.Column >= 3 && Node.Column <= 8 && Node.Row >= 8 && Node.Row <= 35)
        {
            Project = Node.TechId;
            break;
        }
    }
    if (!TestTrue(TEXT("The catalog includes an interior graph card"), Project > 0)) { return false; }

    TArray<int32> Selected;
    TStrongObjectPtr<UPaxResearchGraphWidget> Graph(NewObject<UPaxResearchGraphWidget>(GetTransientPackage()));
    Graph->OnProjectSelected.BindLambda([&Selected](int32 Id) { Selected.Add(Id); });
    Graph->FocusProject(Project);
    const auto Slate = Graph->TakeWidget();

    const FVector2D Size(820., 520.);
    const FGeometry Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
    const FVector2D Center((148. + Size.X) * .5, Size.Y * .44);
    const auto Touch = [Geometry](uint32 Id, const FVector2D& Position, const FVector2D& Before, bool bDown)
    {
        return FPointerEvent(uint32(0), Id, Geometry.LocalToAbsolute(Position), Geometry.LocalToAbsolute(Before), 1.f, bDown);
    };
    const auto Down = [&](uint32 Id, const FVector2D& At) { return Slate->OnTouchStarted(Geometry, Touch(Id, At, At, true)); };
    const auto Up = [&](uint32 Id, const FVector2D& At) { return Slate->OnTouchEnded(Geometry, Touch(Id, At, At, false)); };
    const auto Tap = [&](const FVector2D& At) { Down(0, At); Up(0, At); };

    Tap(Center);
    if (!TestTrue(TEXT("An ordinary touch selects the focused project once"), Selected.Num() == 1 && Selected[0] == Project))
    {
        return false;
    }
    Selected.Reset();

    for (const uint32 FirstRelease : {uint32(0), uint32(1)})
    {
        const FVector2D Contacts[] = {Center, Center + FVector2D(40., 0.)};
        TestTrue(TEXT("Both graph contacts capture their own Slate pointer"),
            Down(0, Contacts[0]).GetMouseCaptor().Get() == &Slate.Get()
            && Down(1, Contacts[1]).GetMouseCaptor().Get() == &Slate.Get());
        TestTrue(TEXT("Either lifted finger remains owned by the graph"),
            Up(FirstRelease, Contacts[FirstRelease]).IsEventHandled());
        Slate->OnMouseCaptureLost(FCaptureLostEvent(0, FirstRelease));
        TestTrue(TEXT("The last finger also remains owned until release"),
            Up(1 - FirstRelease, Contacts[1 - FirstRelease]).IsEventHandled());
        TestTrue(TEXT("Two contacts without movement never produce a project tap"), Selected.IsEmpty());
        Selected.Reset();
    }

    // This point is above the unzoomed project. An off-centre 1.5x pinch puts
    // it inside the same card only when the centroid is used as the zoom anchor.
    const FVector2D ZoomedProject = Center + FVector2D(0., -48.);
    Tap(ZoomedProject);
    TestFalse(TEXT("The witness point starts outside the focused project"), Selected.Contains(Project));
    Selected.Reset();

    const FVector2D Pin = Center + FVector2D(0., 20.);
    const FVector2D Left = Pin + FVector2D(-80., 0.);
    const FVector2D Right = Pin + FVector2D(80., 0.);
    const FVector2D MovedLeft = Pin + FVector2D(-120., 0.);
    const FVector2D MovedRight = Pin + FVector2D(120., 0.);
    Down(0, Left);
    Down(1, Right);
    TestTrue(TEXT("The actual Slate first-move handler consumes the first pinch delta"),
        Slate->OnTouchFirstMove(Geometry, Touch(0, MovedLeft, Left, true)).IsEventHandled());
    TestTrue(TEXT("The second touch continues the same pinch"),
        Slate->OnTouchMoved(Geometry, Touch(1, MovedRight, Right, true)).IsEventHandled());
    Up(0, MovedLeft);
    Up(1, MovedRight);
    TestTrue(TEXT("Pinch releases trigger no project selection"), Selected.IsEmpty());
    Tap(ZoomedProject);
    TestTrue(TEXT("The anchored zoom makes a previously external point select the intended project"),
        Selected.Num() == 1 && Selected[0] == Project);
    Selected.Reset();

    Down(0, ZoomedProject);
    Slate->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
    Up(0, ZoomedProject);
    TestTrue(TEXT("A canceled touch cannot select after capture is lost"), Selected.IsEmpty());
    Tap(ZoomedProject);
    TestTrue(TEXT("Single-tap selection recovers after an interrupted gesture"),
        Selected.Num() == 1 && Selected[0] == Project);
    return true;
}
