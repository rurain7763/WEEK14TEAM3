#pragma once

#include "Core/Delegate/Delegate.h"
#include "Core/EngineString.h"

struct FWorldContext;
class UWorld;

struct FCoreUObjectDelegates
{
	inline static TDelegate<const FWorldContext&, const FString&> PreLoadMapWithContext;
	// nullptr indicates that LoadMap did not produce a playable world.
	inline static TDelegate<UWorld*> PostLoadMapWithWorld;
};
