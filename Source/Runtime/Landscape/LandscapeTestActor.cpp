#include "EnginePCH.h"
#include "Landscape/LandscapeTestActor.h"

#include "Landscape/Landscape.h"
#include "Landscape/LandscapeComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Physics/PhysScene.h"
#include "Physics/PhysicsMath.h"

#include <PxPhysicsAPI.h>
#include <cmath>

ALandscapeTestActor::ALandscapeTestActor()
{
	SetRootComponent(CreateDefaultSubobject<ULandscapeComponent>("LandscapeComponent"));
}

void ALandscapeTestActor::BeginPlay()
{
	Super::BeginPlay();

	const ULevel* Level = GetWorld()->GetPersistentLevel();
	for (AActor* Actor : Level->GetActors())
	{
		const ALandscapeActor* Landscape = Cast<ALandscapeActor>(Actor);
		if (!Landscape)
			continue;

		struct FSurfaceTestCase
		{
			const char* Name;
			FVector Offset;
			float ExpectedHeight;
			FVector ExpectedNormal;
			bool bExpectedFound = true;
		};

		constexpr float Diagonal = 0.70710678f;
		constexpr float PeakNormalZ = 0.24253563f;
		constexpr float DepressionNormalZ = 0.31622777f;
		const FSurfaceTestCase Cases[] = {
			{"Flat", FVector(5.f, -10.f, -100.f), 120.f, FVector(0.f, 0.f, 1.f)},
			{"Flat with different query Z", FVector(5.f, -10.f, 200.f), 120.f, FVector(0.f, 0.f, 1.f)},
			{"Slope", FVector(5.f, 10.f, -100.f), 130.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Internal grid line", FVector(0.f, 10.f, 0.f), 130.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Internal sample", FVector(0.f, 20.f, 0.f), 140.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Asymmetric quad upper triangle", FVector(35.f, -145.f, 0.f), 125.f, FVector(Diagonal, 0.f, Diagonal)},
			{"Asymmetric quad lower triangle", FVector(25.f, -152.f, 0.f), 128.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Asymmetric quad diagonal", FVector(30.f, -150.f, 0.f), 130.f, FVector(Diagonal, 0.f, Diagonal)},
			{"Peak upper triangle", FVector(-245.f, -405.f, 0.f), 140.f, FVector(4.f * PeakNormalZ, 0.f, PeakNormalZ)},
			{"Peak lower triangle", FVector(-255.f, -415.f, 0.f), 140.f, FVector(0.f, -4.f * PeakNormalZ, PeakNormalZ)},
			{"Depression upper triangle", FVector(415.f, -285.f, 0.f), 105.f, FVector(-3.f * DepressionNormalZ, 0.f, DepressionNormalZ)},
			{"Depression lower triangle", FVector(405.f, -295.f, 0.f), 105.f, FVector(0.f, 3.f * DepressionNormalZ, DepressionNormalZ)},
			{"Top edge", FVector(640.f, 10.f, 0.f), 130.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Bottom edge", FVector(-640.f, 10.f, 0.f), 130.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Left edge", FVector(5.f, -640.f, 0.f), 120.f, FVector(0.f, 0.f, 1.f)},
			{"Right edge", FVector(5.f, 640.f, 0.f), 760.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Top-left corner", FVector(640.f, -640.f, 0.f), 120.f, FVector(0.f, 0.f, 1.f)},
			{"Bottom-left corner", FVector(-640.f, -640.f, 0.f), 120.f, FVector(0.f, 0.f, 1.f)},
			{"Top-right corner", FVector(640.f, 640.f, 0.f), 760.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Bottom-right corner", FVector(-640.f, 640.f, 0.f), 760.f, FVector(0.f, -Diagonal, Diagonal)},
			{"Outside top", FVector(641.f, 0.f, 0.f), 0.f, FVector(0.f, 0.f, 0.f), false},
			{"Outside bottom", FVector(-641.f, 0.f, 0.f), 0.f, FVector(0.f, 0.f, 0.f), false},
			{"Outside left", FVector(0.f, -641.f, 0.f), 0.f, FVector(0.f, 0.f, 0.f), false},
			{"Outside right", FVector(0.f, 641.f, 0.f), 0.f, FVector(0.f, 0.f, 0.f), false},
		};

		int32 PassedCount = 0;
		int32 CaseCount = 0;
		int32 RayPassedCount = 0;
		int32 RayCaseCount = 0;
		int32 ChannelHitCount = 0;
		const FPhysScene* PhysicsScene = GetWorld()->GetPhysicsScene();
		const FVector RayExtent(0.f, 0.f, 2000.f);
		for (const FSurfaceTestCase& Test : Cases)
		{
			const FVector Query = Landscape->GetActorLocation() + Test.Offset;
			FLandscapeSurface Surface{};
			const bool bFound = Landscape->TryGetSurfaceAtLocation(Query, Surface);
			constexpr float Tolerance = 0.001f;
			const bool bPassed = bFound == Test.bExpectedFound && (!bFound ||
				(std::abs(Surface.Location.X - Query.X) < Tolerance &&
				 std::abs(Surface.Location.Y - Query.Y) < Tolerance &&
				 std::abs(Surface.Location.Z - Test.ExpectedHeight) < Tolerance &&
				 std::abs(Surface.Normal.X - Test.ExpectedNormal.X) < Tolerance &&
				 std::abs(Surface.Normal.Y - Test.ExpectedNormal.Y) < Tolerance &&
				 std::abs(Surface.Normal.Z - Test.ExpectedNormal.Z) < Tolerance));

			++CaseCount;
			if (bPassed)
				++PassedCount;

			KRS_LOG(Info, "[LandscapeSurfaceTest] {} {}: found={}, expected={}, height={}, expected={}, normal=({}, {}, {}), expected=({}, {}, {})",
				bPassed ? "PASS" : "FAIL", Test.Name, bFound, Test.bExpectedFound, Surface.Location.Z, Test.ExpectedHeight,
				Surface.Normal.X, Surface.Normal.Y, Surface.Normal.Z,
				Test.ExpectedNormal.X, Test.ExpectedNormal.Y, Test.ExpectedNormal.Z);

			// Interior and outside points avoid ambiguous normals on edges and shared diagonals.
			if (Test.bExpectedFound && (std::abs(Test.Offset.X) == 640.f || std::abs(Test.Offset.Y) == 640.f ||
				Test.Offset.X == 0.f || FString(Test.Name) == "Asymmetric quad diagonal"))
				continue;

			const FVector RayCenter(Query.X, Query.Y, Landscape->GetActorLocation().Z);
			FHitResult ChannelHit;
			const bool bChannelHit = GetWorld()->LineTraceSingleByChannel(ChannelHit,
				RayCenter + RayExtent, RayCenter - RayExtent, ECC_Visibility);
			if (bChannelHit)
				++ChannelHitCount;

			// A static PhysX query also exercises the heightfield when the engine channel filter rejects it.
			physx::PxRaycastBuffer RawHit;
			const bool bPhysicsReady = PhysicsScene && PhysicsScene->IsInitialized();
			if (bPhysicsReady)
			{
				const physx::PxQueryFilterData StaticOnly(physx::PxQueryFlag::eSTATIC);
				PhysicsScene->GetPhysXScene()->raycast(PhysicsMath::ToPx(RayCenter + RayExtent),
					PhysicsMath::ToPx(FVector(0.f, 0.f, -1.f)), 2.f * RayExtent.Z,
					RawHit, physx::PxHitFlag::eDEFAULT, StaticOnly);
			}

			const bool bHitTerrain = RawHit.hasBlock && RawHit.block.shape &&
				RawHit.block.shape->getGeometryType() == physx::PxGeometryType::eHEIGHTFIELD;
			const FVector RayPosition = bHitTerrain ? PhysicsMath::FromPx(RawHit.block.position) : FVector::ZeroVector;
			const FVector RayNormal = bHitTerrain ? PhysicsMath::FromPx(RawHit.block.normal) : FVector::ZeroVector;
			constexpr float RayTolerance = 0.01f;
			const bool bRayPassed = bPhysicsReady && bPassed &&
				(bHitTerrain ? bFound && (RayPosition - Surface.Location).Size() < RayTolerance &&
				 (RayNormal - Surface.Normal).Size() < RayTolerance : !bFound && !RawHit.hasBlock);
			++RayCaseCount;
			if (bRayPassed)
				++RayPassedCount;

			KRS_LOG(Info, "[LandscapeRayTest] {} {}: visibilityHit={}, heightfieldHit={}, rayZ={}, cpuZ={}, rayNormal=({}, {}, {}), cpuNormal=({}, {}, {})",
				bRayPassed ? "PASS" : "FAIL", Test.Name, bChannelHit, bHitTerrain, RayPosition.Z, Surface.Location.Z,
				RayNormal.X, RayNormal.Y, RayNormal.Z, Surface.Normal.X, Surface.Normal.Y, Surface.Normal.Z);
		}
		KRS_LOG(Info, "[LandscapeSurfaceTest] {}/{} passed", PassedCount, CaseCount);
		KRS_LOG(Info, "[LandscapeRayTest] {}/{} passed, Visibility hits={}", RayPassedCount, RayCaseCount, ChannelHitCount);
		return;
	}

	KRS_LOG(Error, "[LandscapeSurfaceTest] No landscape in test scene");
}
