#pragma once

#include "Collision/CollisionTypes.h"
#include "Math/Vector.h"
#include <PxPhysicsAPI.h>
#include <memory>
#include <vector>

class UBodySetup;
struct FKAggregateGeom;

struct FPhysXShape
{
	physx::PxGeometryHolder Geometry;
	physx::PxTransform Pose;
	ECollisionEnabled Collision = ECollisionEnabled::QueryAndPhysics;
	bool ContributesToMass = true;
	std::shared_ptr<physx::PxConvexMesh> ConvexMesh;
};

bool BuildPhysXShapes(const FKAggregateGeom& Geometry, UBodySetup* Setup,
	const FVector& Scale, physx::PxPhysics& Physics, std::vector<FPhysXShape>& Shapes);
