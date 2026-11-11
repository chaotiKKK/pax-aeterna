#pragma once

#include <cstdint>
#include <string>

// Reiner Game-State ohne Engine-Typen (UObject/Actor/UStruct) - nur Daten.
class FPaxGameState
{
public:
    int32_t Id;
    std::string Name;

    FPaxGameState();
    FPaxGameState(int32_t InId, const std::string& InName);
};
