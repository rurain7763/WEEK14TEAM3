#include "EnginePCH.h"
#include "TopDown/TopDownGameMode.h"
#include "TopDown/TopDownCharacter.h"
#include "TopDown/TopDownPlayerController.h"

ATopDownGameMode::ATopDownGameMode()
{
	DefaultPawnClass = ATopDownCharacter::StaticClass();
	PlayerControllerClass = ATopDownPlayerController::StaticClass();
}
