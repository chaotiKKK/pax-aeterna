#pragma once

// Opt-in native campaign stress probe. Inactive without -PaxCampaignBenchmark.
// Integrate these two calls in PaxGame's existing module startup/shutdown.
void StartPaxCampaignBenchmark();
void StopPaxCampaignBenchmark();
