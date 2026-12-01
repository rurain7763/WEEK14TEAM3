#include "EnginePCH.h"
#include "Volume.h"
#include "Components/BrushComponent.h"

AVolume::AVolume()
{
	BrushComponent = CreateDefaultSubobject<UBrushComponent>("BrushComponent");
	SetRootComponent(BrushComponent);
}

FBox AVolume::GetBounds() const
{
	return BrushComponent ? BrushComponent->CalcBounds() : FBox(0);
}
