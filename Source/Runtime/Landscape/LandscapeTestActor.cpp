#include "EnginePCH.h"
#include "Landscape/LandscapeTestActor.h"

#include "Landscape/LandscapeComponent.h"

ALandscapeTestActor::ALandscapeTestActor()
{
	SetRootComponent(CreateDefaultSubobject<ULandscapeComponent>("LandscapeComponent"));
}
