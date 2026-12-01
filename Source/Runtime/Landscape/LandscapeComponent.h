#pragma once

#include "Components/PrimitiveComponent.h"
#include "LandscapeComponent.generated.h"

UCLASS()
class ULandscapeComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	ULandscapeComponent();

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	bool LineTraceComponentLocal(const FRay& LocalRay, float& OutT) override;
	bool GetSplatCoordinates(const FVector& WorldPoint, FVector2& OutUV, FVector2& OutWorldSize) const;

	void SetSectionBase(int32 X, int32 Y);

	FBox CalcLocalBounds() const override;

	inline int32 GetSectionBaseX() const
	{
		return SectionBaseX;
	}

	inline int32 GetSectionBaseY() const
	{
		return SectionBaseY;
	}

	void SetComponentSizeQuads(int32 InComponentSizeQuads);

	inline int32 GetComponentSizeQuads() const
	{
		return ComponentSizeQuads;
	}

private:
	UPROPERTY(EditAnywhere)
	int32 SectionBaseX = 0;

	UPROPERTY(EditAnywhere)
	int32 SectionBaseY = 0;

	UPROPERTY(EditAnywhere)
	int32 ComponentSizeQuads = 64;
};
