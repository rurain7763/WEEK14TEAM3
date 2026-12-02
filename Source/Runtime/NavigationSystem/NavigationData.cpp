#include "EnginePCH.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "UObject/Casts.h"
#include "Render/LineBatcher.h"

ANavigationData::ANavigationData()
{
	// UE: RootComponent = CreateDefaultSubobject<USceneComponent>("RootComponent")
	SetRootComponent(CreateDefaultSubobject<USceneComponent>("RootComponent"));
}

ANavigationData::~ANavigationData()
{
	// 생성기는 이 액터(DestNavMesh)를 가리키므로 액터보다 먼저 정리한다
	if (NavDataGeneratorPtr)
	{
		NavDataGeneratorPtr->CancelBuild();
		NavDataGeneratorPtr.reset();
	}
}

void ANavigationData::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = Cast<UNavigationSystemV1>(World->GetNavigationSystem()))
		{
			NavSys->RegisterNavData(this);
		}
	}
}

void ANavigationData::PostUnregisterAllComponents()
{
	Super::PostUnregisterAllComponents();

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = Cast<UNavigationSystemV1>(World->GetNavigationSystem()))
		{
			NavSys->UnregisterNavData(this);
		}
	}
}

void ANavigationData::RebuildAll()
{
	ConditionalConstructGenerator();

	if (NavDataGeneratorPtr)
	{
		NavDataGeneratorPtr->RebuildAll();
	}
}

void ANavigationData::RebuildDirtyAreas(const TArray<FNavigationDirtyArea>& DirtyAreas)
{
	ConditionalConstructGenerator();

	if (NavDataGeneratorPtr)
	{
		NavDataGeneratorPtr->RebuildDirtyAreas(DirtyAreas);
	}
}

void ANavigationData::ConditionalConstructGenerator()
{
	// UE는 월드 설정(런타임 생성 모드, 에디터 여부)을 보고 생성기를 만들지 정한다. Kurisu는 없으면 항상 만든다.
	if (NavDataGeneratorPtr == nullptr)
	{
		ConstructGenerator();
	}
}

void ANavigationData::RequestDrawingUpdate()
{
	// UE: RenderingComp->MarkRenderStateDirty() → 프록시가 다음 프레임에 그림을 다시 모은다
	if (RenderingComp && RenderingComp->IsRegistered())
	{
		RenderingComp->MarkRenderStateDirty();
	}
}

FPathFindingResult ANavigationData::FindPath(const FPathFindingQuery& Query) const
{
	if (FindPathImplementation == nullptr)
	{
		return FPathFindingResult(ENavigationQueryResult::Error);
	}
	return (*FindPathImplementation)(Query);
}

void ANavigationData::RegisterActivePath(const FNavPathSharedPtr& Path) const
{
	if (!Path)
	{
		return;
	}

	// 같은 경로 객체를 재사용해 다시 찾으면 중복으로 쌓이지 않게 한다. 사라진 경로도 이참에 뺀다.
	for (int32 i = ActivePaths.Num() - 1; i >= 0; --i)
	{
		const FNavPathSharedPtr Existing = ActivePaths[i].lock();
		if (!Existing)
		{
			ActivePaths.RemoveAt(i);
		}
		else if (Existing == Path)
		{
			return;
		}
	}
	ActivePaths.Add(Path);
}

void ANavigationData::InvalidateActivePaths()
{
	for (int32 i = ActivePaths.Num() - 1; i >= 0; --i)
	{
		if (const FNavPathSharedPtr Path = ActivePaths[i].lock())
		{
			Path->Invalidate();
		}
		else
		{
			ActivePaths.RemoveAt(i);
		}
	}
}

void FNavigationPath::DebugDraw(FLineBatcher& LineBatcher, int32 NextPathPointIndex) const
{
	if (PathPoints.Num() == 0)
		return;

	// NavMesh 면(바닥에서 DrawOffset만큼 뜸)에 묻히지 않게 조금 더 띄운다
	const FVector DrawOffset(0.0f, 0.0f, 20.0f);
	const FVector4 PassedColor(0.5f, 0.5f, 0.5f, 1.0f);
	const FVector4 PathColor = bIsPartial ? FVector4(1.0f, 0.5f, 0.0f, 1.0f) : FVector4(1.0f, 0.9f, 0.0f, 1.0f);

	for (int32 i = 0; i < PathPoints.Num(); ++i)
	{
		const FVector Point = PathPoints[i].Location + DrawOffset;
		// 이미 지난 꺾임점은 회색, 지금 향하는 점은 크게, 나머지는 작게
		const bool bPassed = i < NextPathPointIndex;
		const bool bCurrent = i == NextPathPointIndex;
		LineBatcher.AddSphere(Point, bCurrent ? 18.0f : 8.0f, bPassed ? PassedColor : PathColor, 12);

		if (i > 0)
		{
			// 구간 i-1 → i는 끝점(i)이 다음 목표 이하이면 이미 지났거나 지나는 중이다
			const FVector Prev = PathPoints[i - 1].Location + DrawOffset;
			LineBatcher.AddLine(Prev, Point, i < NextPathPointIndex ? PassedColor : PathColor);
		}
	}
}
