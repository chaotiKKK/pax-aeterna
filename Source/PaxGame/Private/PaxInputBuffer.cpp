#include "PaxInputBuffer.h"

double FPaxInputBuffer::WindowSeconds() { return .22; }
double FPaxInputBuffer::ActionLockSeconds() { return .16; }
double FPaxInputBuffer::DismissLockSeconds() { return .18; }

void FPaxInputBuffer::Press(int32 InSerial, double Now)
{
    if (Serial != 0) { ++ReplacedCount; }
    Serial = InSerial;
    ExpiresAt = Now + WindowSeconds();
}

bool FPaxInputBuffer::HasPending(double Now)
{
    if (Serial == 0) { return false; }
    if (Now > ExpiresAt) { Clear(); return false; }
    return true;
}

int32 FPaxInputBuffer::Take(double Now)
{
    if (Serial == 0) { return 0; }
    const int32 Result = Now <= ExpiresAt ? Serial : 0;
    Clear();
    return Result;
}

void FPaxInputBuffer::Clear()
{
    Serial = 0;
    ExpiresAt = 0.;
}
