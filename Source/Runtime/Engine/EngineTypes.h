#pragma once

#include "Core/Types.h"
#include "Core/EngineString.h"
#include "Containers/Array.h"

enum ETravelType : uint8
{
	TRAVEL_Absolute,
	TRAVEL_Partial,
	TRAVEL_Relative,
};

struct FURL
{
	FURL() = default;
	FURL(const FURL* Base, const FString& TextURL, ETravelType Type);

	FString Map;
	FString Portal;
	TArray<FString> Op;
	bool Valid = false;
};

namespace EEndPlayReason
{
	enum Type : uint8
	{
		Destroyed,
		LevelTransition,
		EndPlayInEditor,
		RemovedFromWorld,
		Quit,
	};
}

enum class EWorldType : uint8
{
	None,
	Game,
	Editor,
	PIE,
	EditorPreview,
};
