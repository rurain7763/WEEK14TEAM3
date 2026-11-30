#include "EnginePCH.h"
#include "LandscapeComponent.h"
#include "LandscapeRender.h"

ULandscapeComponent::ULandscapeComponent()
{
}

FPrimitiveSceneProxy* ULandscapeComponent::CreateSceneProxy()
{
	return new FLandscapeSceneProxy(this);
}

void ULandscapeComponent::SetSectionBase(int32 X, int32 Y)
{
	if (SectionBaseX == X && SectionBaseY == Y)
	{
		return;
	}

	SectionBaseX = X;
	SectionBaseY = Y;

	FPrimitiveSceneProxy* Proxy = GetSceneProxy();
	if (Proxy)
	{
		Proxy->UpdateRenderState();
	}
}

FBox ULandscapeComponent::CalcLocalBounds() const
{
	FLandscapeSceneProxy* Proxy = static_cast<FLandscapeSceneProxy*>(GetSceneProxy());
	return Proxy ? Proxy->GetLocalBounds() : Super::CalcLocalBounds();
}

void ULandscapeComponent::SetComponentSizeQuads(int32 InComponentSizeQuads)
{
	if (ComponentSizeQuads == InComponentSizeQuads)
	{
		return;
	}

	ComponentSizeQuads = InComponentSizeQuads;

	FPrimitiveSceneProxy* Proxy = GetSceneProxy();
	if (Proxy)
	{
		Proxy->UpdateRenderState();
	}
}
