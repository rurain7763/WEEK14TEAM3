#include "EnginePCH.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "Landscape/Landscape.h"
#include "Core/Misc/ScopeExit.h"
#include "Engine/World.h"
#include "Math/Box.h"
#include "NavigationSystem/RecastGeometryExport.h"
#include "Physics/PhysScene.h"
#include "Physics/PhysicsFilter.h"
#include "Physics/PhysicsMath.h"
#include <PxPhysicsAPI.h>
#include <cfloat>

namespace
{
	struct FLandscapePhysicsSetup
	{
		physx::PxFilterData FilterData;
		TArray<physx::PxHeightFieldSample> Samples;
		float HeightScale = 0.01f;
		float RowSampleScale = 1.f;
		float ColumnSampleScale = 1.f;
		uint32 RowCount = 0;
		uint32 ColumnCount = 0;
		FVector GeometryPosition = FVector::ZeroVector;
	};

	struct FLandscapePhysicsInstance
	{
		physx::PxRigidStatic* Actor = nullptr;

		bool Init(const FLandscapePhysicsSetup& Setup, FPhysScene& Scene);
		void Term();
	};
}

ULandscapeHeightfieldCollisionComponent::ULandscapeHeightfieldCollisionComponent()
{
	bCanEverAffectNavigation = true;
	bHasCustomNavigableGeometry = EHasCustomNavigableGeometry::Yes;
}

void ULandscapeHeightfieldCollisionComponent::SetSectionBase(int32 X, int32 Y)
{
	if (SectionBaseX == X && SectionBaseY == Y)
	{
		return;
	}

	SectionBaseX = X;
	SectionBaseY = Y;
}

FBox ULandscapeHeightfieldCollisionComponent::CalcLocalBounds() const
{
	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	if (!Landscape || !Landscape->HasHeightMap() || CollisionSizeQuads <= 0)
	{
		return Super::CalcLocalBounds();
	}

	const int32 VertexCount = CollisionSizeQuads + 1;
	const int32 Width = Landscape->GetHeightMapWidth();
	float MinZ = FLT_MAX;
	float MaxZ = -FLT_MAX;
	for (int32 Row = 0; Row < VertexCount; ++Row)
	{
		for (int32 Column = 0; Column < VertexCount; ++Column)
		{
			const float Z = Landscape->GetScaledHeight((SectionBaseY + Row) * Width + (SectionBaseX + Column));
			MinZ = std::min(MinZ, Z);
			MaxZ = std::max(MaxZ, Z);
		}
	}

	const float HalfSize = LandscapeDefaultQuadSize * 0.5f;
	return FBox(FVector(-HalfSize, -HalfSize, MinZ), FVector(HalfSize, HalfSize, MaxZ));
}

bool ULandscapeHeightfieldCollisionComponent::DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const
{
	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	if (!Landscape || !Landscape->HasHeightMap() || CollisionSizeQuads <= 0)
	{
		return false;
	}

	int32 VertexCount = CollisionSizeQuads + 1;
	const int32 Width = Landscape->GetHeightMapWidth();
	const float Spacing = LandscapeDefaultQuadSize / CollisionSizeQuads;
	const float HalfSize = LandscapeDefaultQuadSize * 0.5f;

	// 정점 : 행은 +X에서 -X로, 열은 -Y에서 +Y로
	TArray<FVector> Positions;
	Positions.Reserve(VertexCount * VertexCount);
	for (int32 Row = 0; Row < VertexCount; ++Row)
	{
		for (int32 Column = 0; Column < VertexCount; ++Column)
		{
			const float Z = Landscape->GetScaledHeight((SectionBaseY + Row) * Width + (SectionBaseX + Column));
			const float X = HalfSize - Row * Spacing;
			const float Y = -HalfSize + Column * Spacing;
			Positions.Add(FVector(X, Y, Z));
		}
	}

	// 인덱스: 칸마다 좌상단→우하단 대각선으로 두 삼각형 (PhysX tessFlag, 렌더 LOD 0 인덱스와 같다)
	// 쿼드당 6개 Index
	TArray<int32> Indices;
	Indices.Reserve(CollisionSizeQuads * CollisionSizeQuads * 6);
	for (int32 Row = 0; Row < CollisionSizeQuads; ++Row)
	{
		for (int32 Column = 0; Column < CollisionSizeQuads; ++Column)
		{
			const int32 LT = Row * VertexCount + Column;
			const int32 RT = LT + 1;
			const int32 LB = LT + VertexCount;
			const int32 RB = LB + 1;

			Indices.Add(LT);
			Indices.Add(RT);
			Indices.Add(RB);
			Indices.Add(LT);
			Indices.Add(RB);
			Indices.Add(LB);
		}
	}

	GeomExport.ExportCustomMesh(Positions.GetData(), Positions.Num(), Indices.GetData(), Indices.Num(), GetNavigableGeometryTransform());
	//기본 export는 비활성화
	return false;

}

bool ULandscapeHeightfieldCollisionComponent::ShouldCreatePhysicsState() const
{
	const UWorld* World = GetWorld();
	if (GetCollisionEnabled() == ECollisionEnabled::NoCollision || !World || !World->IsPhysicsActive())
	{
		return false;
	}

	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	return Landscape && Landscape->HasHeightMap();
}

bool ULandscapeHeightfieldCollisionComponent::OnCreatePhysicsState()
{
	SetSimulatePhysics(false);
	SetMobility(EComponentMobility::Static);
	SetCollisionResponseToChannel(ECollisionChannel::ECC_Visibility, ECollisionResponse::ECR_Block);

	ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());

	FPhysScene* Scene = GetWorld()->GetPhysicsScene();

	int32 VertexCount = CollisionSizeQuads + 1;

	FLandscapePhysicsSetup Setup;
	Setup.FilterData = PhysicsFilter::MakeFilterData(GetBodyInstance());
	Setup.Samples.SetNum(VertexCount * VertexCount);
	for (int32 RowIndex = 0; RowIndex < VertexCount; RowIndex++)
	{
		for (int32 ColumnIndex = 0; ColumnIndex < VertexCount; ColumnIndex++)
		{
			int32 SampleIndex = RowIndex * VertexCount + ColumnIndex;
			int32 HeightMapIndex = (SectionBaseY + RowIndex) * Landscape->GetHeightMapWidth() + (SectionBaseX + ColumnIndex);

			auto& Sample = Setup.Samples[SampleIndex];
			Sample.height = Landscape->GetHeight(HeightMapIndex);
			Sample.materialIndex0 = 0;
			Sample.materialIndex1 = 0;
			Sample.setTessFlag(); // 삼각형 분할 플래그를 설정 (우리 엔진에서는 좌상단에서 우하단 대각선으로 그어서 Quad를 만듬)
		}
	}

	Setup.RowCount = VertexCount;
	Setup.ColumnCount = VertexCount;
	Setup.HeightScale = Landscape->GetHeightMapScale();
	Setup.RowSampleScale = LandscapeDefaultQuadSize / CollisionSizeQuads;
	Setup.ColumnSampleScale = LandscapeDefaultQuadSize / CollisionSizeQuads;
	Setup.GeometryPosition = GetWorldLocation();

	FLandscapePhysicsInstance PhysicsInstance;

	bool bSuccess = PhysicsInstance.Init(Setup, *Scene) && BodyInstance.InitBodyFromExisting(PhysicsInstance.Actor, this, *Scene);
	if (!bSuccess)
	{
		PhysicsInstance.Term();
	}

	return bSuccess;
}

void ULandscapeHeightfieldCollisionComponent::OnDestroyPhysicsState()
{
	BodyInstance.TermBody();
}

void ULandscapeHeightfieldCollisionComponent::SetCollisionSizeQuads(int32 InComponentSizeQuads)
{
	if (CollisionSizeQuads == InComponentSizeQuads)
	{
		return;
	}

	CollisionSizeQuads = InComponentSizeQuads;
}

bool FLandscapePhysicsInstance::Init(const FLandscapePhysicsSetup& Setup, FPhysScene& Scene)
{
	using namespace physx;

	PxPhysics* CorePhysics = Scene.GetPhysics();

	PxCookingParams Parameters(CorePhysics->getTolerancesScale());
	PxCooking* Cooking = PxCreateCooking(PX_PHYSICS_VERSION, CorePhysics->getFoundation(), Parameters);
	if (!Cooking)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Cooking->release();
	};

	PxHeightFieldDesc Desc;
	Desc.nbRows = Setup.RowCount;
	Desc.nbColumns = Setup.ColumnCount;
	Desc.samples.data = Setup.Samples.GetData();
	Desc.samples.stride = sizeof(physx::PxHeightFieldSample);

	PxHeightField* Field = Cooking->createHeightField(Desc, CorePhysics->getPhysicsInsertionCallback());
	if (!Field)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Field->release();
	};

	PxMaterial* DefaultMaterial = Scene.AcquireMaterial(nullptr);

	const PxHeightFieldGeometry Geometry(Field, PxMeshGeometryFlags(), Setup.HeightScale, Setup.RowSampleScale, Setup.ColumnSampleScale);

	const PxQuat Rotation = PxQuat(PxPi, PxVec3(0.f, 0.f, 1.f)) * PxQuat(PxHalfPi, PxVec3(1.f, 0.f, 0.f));
	Actor = CorePhysics->createRigidStatic(PxTransform(PhysicsMath::ToPx(Setup.GeometryPosition + FVector(LandscapeDefaultQuadSize * 0.5f, -LandscapeDefaultQuadSize * 0.5f, 0.f)), Rotation));
	if (!Actor)
	{
		return false;
	}

	PxShape* Shape = CorePhysics->createShape(Geometry, *DefaultMaterial);
	if (!Shape)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Shape->release();
	};

	Shape->setSimulationFilterData(Setup.FilterData);

	if (!Actor->attachShape(*Shape))
	{
		return false;
	}

	return true;
}

void FLandscapePhysicsInstance::Term()
{
	if (!Actor)
	{
		return;
	}

	if (Actor->getScene())
	{
		Actor->getScene()->removeActor(*Actor);
	}

	Actor->release();
	Actor = nullptr;
}
