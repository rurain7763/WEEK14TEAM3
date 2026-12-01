#include "EnginePCH.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "UObject/Casts.h"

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
