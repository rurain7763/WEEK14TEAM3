#include "EnginePCH.h"
#include "BrushComponent.h"
#include "GameFramework/Volume.h"
#include "Render/LineBatcher.h"
#include "UObject/UObjectIterator.h"
#include "UObject/Casts.h"

UBrushComponent::UBrushComponent()
{
	bCastShadow = false;
	bReceiveShadow = false;
	BodyInstance.SetCollisionProfileName(FName("NoCollision"));
	// 볼륨은 영역을 나타낼 뿐, 길을 막는 지오메트리가 아니다
	SetCanEverAffectNavigation(false);
}

FBox UBrushComponent::CalcLocalBounds() const
{
	return FBox(FVector(-BrushHalfSize, -BrushHalfSize, -BrushHalfSize), FVector(BrushHalfSize, BrushHalfSize, BrushHalfSize));
}

void UBrushComponent::DrawDebug(FLineBatcher& LineBatcher) const
{
	const AVolume* Volume = Cast<AVolume>(GetOwner());
	const FVector4 Color = Volume ? Volume->GetBrushColor() : FVector4(1.f, 1.f, 1.f, 1.f);
	LineBatcher.AddOrientedBox(CalcLocalBounds(), GetWorldMatrix(), Color);
}

void DrawBrushComponents(UWorld* World, FLineBatcher* LineBatcher)
{
	if (!World || !LineBatcher)
	{
		return;
	}

	for (TObjectIterator<UBrushComponent> It; It; ++It)
	{
		const UBrushComponent* Brush = *It;
		if (Brush && Brush->GetWorld() == World && Brush->IsRegistered())
		{
			Brush->DrawDebug(*LineBatcher);
		}
	}
}
