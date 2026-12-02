#pragma once

#include "Components/PrimitiveComponent.h"
#include "LandscapeHeightfieldCollisionComponent.generated.h"

UCLASS()
class ULandscapeHeightfieldCollisionComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	ULandscapeHeightfieldCollisionComponent();


	void SetSectionBase(int32 X, int32 Y);

	inline int32 GetSectionBaseX() const
	{
		return SectionBaseX;
	}

	inline int32 GetSectionBaseY() const
	{
		return SectionBaseY;
	}

	void SetCollisionSizeQuads(int32 InComponentSizeQuads);

	inline int32 GetCollisionSizeQuads() const
	{
		return CollisionSizeQuads;
	}

	// NavMesh를 위한 Geometry Export
	virtual FBox CalcLocalBounds() const override;
	bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const override;

protected:
	bool ShouldCreatePhysicsState() const override;
	bool OnCreatePhysicsState() override;
	void OnDestroyPhysicsState() override;

private:
	UPROPERTY()
	int32 SectionBaseX = 0;

	UPROPERTY()
	int32 SectionBaseY = 0;

	UPROPERTY()
	int32 CollisionSizeQuads = 0;
};
