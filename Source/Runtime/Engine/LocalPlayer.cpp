#include "EnginePCH.h"
#include "Engine/LocalPlayer.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

bool ULocalPlayer::SpawnPlayActor(const FURL& URL, UWorld* InWorld)
{
	if (!InWorld || PlayerController)
		return false;
	PlayerController = InWorld->SpawnPlayActor(*this, URL);
	return PlayerController != nullptr;
}

APlayerController* ULocalPlayer::GetPlayerController(const UWorld* InWorld) const
{
	return PlayerController && PlayerController->GetWorld() == InWorld ? PlayerController : nullptr;
}
