#pragma once
class APaxSectorSurvivalPlayerController;
// Two-process real NetDriver/RPC probe, inactive without explicit command-line flags.
void StartPaxSectorSurvivalLanTest(APaxSectorSurvivalPlayerController* Controller);
void StopPaxSectorSurvivalLanTest(APaxSectorSurvivalPlayerController* Controller);
