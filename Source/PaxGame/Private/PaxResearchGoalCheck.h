#pragma once

// Opt-in native in-game acceptance check for the research goal chain.
// Inactive without -PaxResearchGoalCheck=<absolute output prefix>.
// Drives the real shell controls from the title screen, selects an unresearched
// goal, lets the campaign clock complete every prerequisite in turn and records
// the live top-center banner for each step as JSON and screenshots. The shipped
// automatic pause settings stay active: the run fails if the game pauses between
// research steps, and expects the normal research-completion pause at the end.
bool StartPaxResearchGoalCheck();
void StopPaxResearchGoalCheck();
