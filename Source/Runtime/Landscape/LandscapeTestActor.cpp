#include "EnginePCH.h"
#include "Landscape/LandscapeTestActor.h"

#include "Landscape/Landscape.h"

ALandscapeTestActor::ALandscapeTestActor()
{
	SetRootComponent(CreateDefaultSubobject<ULandscapeComponent>("LandscapeComponent"));
}
