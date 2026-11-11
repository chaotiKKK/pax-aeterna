#include "FPaxGameState.h"

FPaxGameState::FPaxGameState()
    : Id(0)
    , Name("")
{
}

FPaxGameState::FPaxGameState(int32_t InId, const std::string& InName)
    : Id(InId)
    , Name(InName)
{
}
