#include "EnginePCH.h"
#include "SphereComponent.h"
#include "Physics/Collision.h"
#include "Physics/BodySetup.h"
#include "Render/LineBatcher.h"

float USphereComponent::GetScaledSphereRadius() const
{
	const FVector S = GetWorldScale3D().GetAbs();
	return SphereRadius * std::max({S.X, S.Y, S.Z}); // 비균일 스케일이면 가장 큰 축
}

FBox USphereComponent::CalcLocalBounds() const
{
	const FVector R(SphereRadius, SphereRadius, SphereRadius);
	return FBox{R * -1.0f, R};
}

void USphereComponent::DrawDebug(FLineBatcher* LineBatcher, const FVector4& Color) const
{
	const FVector C = GetWorldLocation();
	const float R = GetScaledSphereRadius();
	constexpr float TwoPi = 2.0f * PI;
	AddWireArc(LineBatcher, C, FVector(1, 0, 0), FVector(0, 1, 0), R, 0, TwoPi, Color);
	AddWireArc(LineBatcher, C, FVector(1, 0, 0), FVector(0, 0, 1), R, 0, TwoPi, Color);
	AddWireArc(LineBatcher, C, FVector(0, 1, 0), FVector(0, 0, 1), R, 0, TwoPi, Color);
}

void USphereComponent::GetCollisionGeometry(FKAggregateGeom& Geometry, const FVector& Scale) const
{
	FKSphereElem Sphere;
	const FVector S = Scale.GetAbs();
	Sphere.Radius = std::max(SphereRadius * std::max({S.X, S.Y, S.Z}), 0.01f);
	Geometry.SphereElems.Add(Sphere);
}
