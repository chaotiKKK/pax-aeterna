cmake_minimum_required(VERSION 3.16)
project(PaxSimTest LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

add_executable(PaxSimTest
    PaxSimTest.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxGameState.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FGalaxyGenerator.cpp
)

target_include_directories(PaxSimTest PRIVATE ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim)

add_test(NAME PaxSimTest COMMAND PaxSimTest)

add_executable(PaxMapPresentationTest ../PaxMapPresentationTest/MapPresentationTests.cpp)
target_include_directories(PaxMapPresentationTest PRIVATE ${CMAKE_SOURCE_DIR}/../../../Source/PaxGame/Private)
add_test(NAME PaxMapPresentationTest COMMAND PaxMapPresentationTest)

add_library(PaxCampaignDomain STATIC
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxPhysicalWorld.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaign.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignCatalog.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignCombat.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignCombatFeedback.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignCodec.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxResearchCatalog.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxResearchGoalPlanner.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignSalvage.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignResearch.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignEconomy.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignLogistics.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignFleets.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignAiBorder.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignFrontier.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignFreePort.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignEvents.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignAbilities.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCampaignAdvancedCombat.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxCombatBalance.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxResearchCombatModel.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FGalaxyGenerator.cpp
)
target_include_directories(PaxCampaignDomain PUBLIC ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim)
add_executable(PaxCampaignTest ../PaxCampaignTest/CampaignTests.cpp)
target_link_libraries(PaxCampaignTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxCampaignTest COMMAND PaxCampaignTest)

# Balance guardrail: headless, deterministic and independent of the Unreal editor.
add_executable(PaxTacticBalance ../PaxTacticBalance/TacticBalanceHarness.cpp)
target_link_libraries(PaxTacticBalance PRIVATE PaxCampaignDomain)
add_executable(PaxJumpPreviewTest ../PaxCampaignTest/JumpPreviewTests.cpp)
target_link_libraries(PaxJumpPreviewTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxJumpPreviewTest COMMAND PaxJumpPreviewTest)
add_executable(PaxFleetRouteTest ../PaxCampaignTest/FleetRouteTests.cpp)
target_link_libraries(PaxFleetRouteTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxFleetRouteTest COMMAND PaxFleetRouteTest)
add_executable(PaxFrontierRangeTest ../PaxCampaignTest/FrontierRangeTests.cpp)
target_link_libraries(PaxFrontierRangeTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxFrontierRangeTest COMMAND PaxFrontierRangeTest)
add_executable(PaxFreeTravelTest ../PaxCampaignTest/FreeTravelTests.cpp)
target_link_libraries(PaxFreeTravelTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxFreeTravelTest COMMAND PaxFreeTravelTest)
add_executable(PaxRangeTacticsTest ../PaxCampaignTest/RangeTacticsTests.cpp)
target_link_libraries(PaxRangeTacticsTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxRangeTacticsTest COMMAND PaxRangeTacticsTest)
add_executable(PaxAiOpeningTest ../PaxCampaignTest/AiOpeningTests.cpp)
target_link_libraries(PaxAiOpeningTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxAiOpeningTest COMMAND PaxAiOpeningTest)
add_executable(PaxExpandedResearchTest ../PaxCampaignTest/ExpandedResearchTests.cpp)
target_link_libraries(PaxExpandedResearchTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxExpandedResearchTest COMMAND PaxExpandedResearchTest)

add_executable(PaxCampaignAbilityTest ../PaxCampaignTest/AbilityCombatTests.cpp)
target_link_libraries(PaxCampaignAbilityTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxCampaignAbilityTest COMMAND PaxCampaignAbilityTest)

add_executable(PaxResearchConsumerTest ../PaxCampaignTest/ResearchConsumerTests.cpp)
target_link_libraries(PaxResearchConsumerTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxResearchConsumerTest COMMAND PaxResearchConsumerTest)

add_executable(PaxCombatConsumerTest ../PaxCampaignTest/CombatConsumerTests.cpp)
target_link_libraries(PaxCombatConsumerTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxCombatConsumerTest COMMAND PaxCombatConsumerTest)

add_executable(PaxCombatFeedbackTest ../PaxCampaignTest/CombatFeedbackTests.cpp)
target_link_libraries(PaxCombatFeedbackTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxCombatFeedbackTest COMMAND PaxCombatFeedbackTest)

add_executable(PaxResearchReachabilityTest ../PaxCampaignTest/ResearchReachabilityTests.cpp)
target_link_libraries(PaxResearchReachabilityTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxResearchReachabilityTest COMMAND PaxResearchReachabilityTest)
set_tests_properties(PaxResearchReachabilityTest PROPERTIES TIMEOUT 1800)

add_executable(PaxRaceBasisTest ../PaxCampaignTest/RaceBasisTests.cpp)
target_link_libraries(PaxRaceBasisTest PRIVATE PaxCampaignDomain)
target_compile_definitions(PaxRaceBasisTest PRIVATE PAX_RACE_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../PaxCampaignTest/FixturesRaceV3")
add_test(NAME PaxRaceBasisTest COMMAND PaxRaceBasisTest)

add_executable(PaxPhysicalWorldTest ../PaxCampaignTest/PhysicalWorldTests.cpp)
target_link_libraries(PaxPhysicalWorldTest PRIVATE PaxCampaignDomain)
target_compile_definitions(PaxPhysicalWorldTest PRIVATE PAX_PHYSICAL_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../PaxCampaignTest/FixturesRaceV3")
add_test(NAME PaxPhysicalWorldTest COMMAND PaxPhysicalWorldTest)

add_executable(PaxSalvageTest ../PaxCampaignTest/SalvageTests.cpp)
target_link_libraries(PaxSalvageTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxSalvageTest COMMAND PaxSalvageTest)

add_executable(PaxDecisionEventsTest ../PaxCampaignTest/DecisionEventsTests.cpp)
target_link_libraries(PaxDecisionEventsTest PRIVATE PaxCampaignDomain)
add_test(NAME PaxDecisionEventsTest COMMAND PaxDecisionEventsTest)

# Campaign-goal and AI-difficulty matrix: 20 seeds per level and goal, headless and deterministic.
add_executable(PaxAiMatrix ../PaxAiMatrix/AiMatrixHarness.cpp)
target_link_libraries(PaxAiMatrix PRIVATE PaxCampaignDomain)
