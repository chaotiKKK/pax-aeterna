#pragma once
#include "CoreMinimal.h"
class UInputComponent;
DECLARE_DELEGATE_TwoParams(FPaxFleetKeyRequest,int32,bool);

namespace PaxFleetInput
{
/** Installs plain1..9 selection and Ctrl+1..9 assignment on the actual input component. */
PAXGAME_API int32 Bind(UInputComponent* Input,const FPaxFleetKeyRequest& Request);
}
