#pragma once

#include "UObject/Class.h"
#include "UObject/Object.h"
#include "LocalPlayer.generated.h"

class APlayerController;
class UWorld;
struct FURL;

UCLASS()
class ULocalPlayer : public UObject
{
	GENERATED_BODY()

public:
	bool SpawnPlayActor(const FURL& URL, UWorld* InWorld);
	APlayerController* GetPlayerController(const UWorld* InWorld) const;
	void SetPlayerController(APlayerController* InPlayerController) { PlayerController = InPlayerController; }

private:
	APlayerController* PlayerController = nullptr;
};
