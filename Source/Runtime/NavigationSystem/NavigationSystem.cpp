#include "EnginePCH.h"
#include "NavigationSystem.h"
#include "NavigationDataHandler.h"
#include "NavigationElement.h"
#include "NavigationData.h"
#include "RecastGeometryExport.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationTestingActor.h"
#include "UObject/UObjectIterator.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "UObject/Casts.h"

// UE: static 설정값. Kurisu는 게임 중 NavMesh 재생성(런타임 생성)이 아직 없으므로 정적 내비게이션으로 둔다.
bool UNavigationSystemV1::bUpdateNavOctreeOnComponentChange = true;
bool UNavigationSystemV1::bStaticRuntimeNavigation = true;

void UNavigationSystemV1::Tick(float DeltaSeconds)
{
	// 1. 볼륨 추가 · 삭제 · 이동을 반영한다. 영역이 바뀌면 전체 재빌드를 요청한다.
	if (PendingNavBoundsUpdates.Num() > 0)
	{
		TArray<FNavigationBoundsUpdateRequest> UpdateRequests = std::move(PendingNavBoundsUpdates);
		PendingNavBoundsUpdates = TArray<FNavigationBoundsUpdateRequest>();
		PerformNavigationBoundsUpdate(UpdateRequests);
	}

	// 잠금 중(기즈모 드래그 등)이면 여기서 멈춘다. 등록 대기열은 컴포넌트마다 마지막 요청만 남으므로,
	// 풀린 뒤 첫 Tick에 마지막 위치로 한 번만 export하고 그 자리 타일만 다시 만든다.
	if (IsNavigationUpdateLocked())
	{
		return;
	}

	// 2. 등록 대기열을 옥트리에 넣는다. 들어오고 빠진 자리는 dirty 영역으로 쌓인다.
	if (DefaultOctreeController.PendingUpdates.Num() > 0)
	{
		ProcessPendingOctreeUpdates();
	}

	// 3. 볼륨은 있는데 NavMesh 액터가 없으면 만든다. 만든 액터는 등록되면서 전체 재빌드를 요청한다.
	SpawnMissingNavigationData();

	// 4. 전체 재빌드가 요청됐으면 하고, 아니면 dirty 영역과 겹치는 타일만 다시 만든다
	if (bFullRebuildRequested && NavDataSet.Num() > 0)
	{
		bFullRebuildRequested = false;
		DefaultDirtyAreasController.Reset();
		for (ANavigationData* NavData : NavDataSet)
		{
			NavData->RebuildAll();
		}
	}
	else if (IsEditorWorld())
	{
		DefaultDirtyAreasController.Tick(NavDataSet);
	}
	else
	{
		// 게임 월드는 정적 내비게이션이다: 처음 한 번 만든 뒤에는 다시 만들지 않는다
		DefaultDirtyAreasController.Reset();
	}
}

void UNavigationSystemV1::InitializeForWorld(UWorld& World)
{
	// UE는 옥트리가 필요한 내비 데이터가 있을 때만(RequiresNavOctree) 만든다. 지금은 항상 만든다.
	ConditionalPopulateNavOctree();
	for (const ULevel* Level : World.GetLevels())
		for (AActor* Actor : Level->GetActors())
		{
			if (!Actor || Actor->IsActorBeingDestroyed())
				continue;

			// 게임 월드에서는 액터 등록 후에 내비 시스템을 만든다.
			if (auto* Volume = Cast<ANavMeshBoundsVolume>(Actor))
				OnNavigationBoundsAdded(Volume);
			if (auto* NavData = Cast<ANavigationData>(Actor))
				RegisterNavData(NavData);

			for (UActorComponent* Component : Actor->GetComponents())
				if (Component->IsRegistered() && Component->bNavigationRelevant)
					OnComponentRegistered(Component);
		}

	ProcessPendingOctreeUpdates();
}

void UNavigationSystemV1::CleanUp()
{
	DestroyNavOctree();
	DefaultDirtyAreasController.Reset();
	RegisteredNavBounds.Empty();
	PendingNavBoundsUpdates.Empty();
	NavDataSet.Empty();
	MainNavData = nullptr;
}

void UNavigationSystemV1::ConditionalPopulateNavOctree()
{
	// UE: 내비 바운드 볼륨이 있으면 그 중심 · 크기로, 없으면 원점 · 반 크기 64000으로 만든다.
	// Kurisu는 월드보다 내비 시스템이 먼저 만들어져 볼륨을 모르므로 기본값을 쓴다. 루트 밖 물체도 루트 노드에 담기므로 빠지지는 않는다.
	FNavigationDataHandler(DefaultOctreeController, DefaultDirtyAreasController).ConstructNavOctree(FVector(0, 0, 0), 64000.f);
	if (DefaultOctreeController.IsValid())
	{
		DefaultOctreeController.NavOctree->GeometryExportDelegate.Add(&FRecastGeometryExport::ExportElementGeometry);

	}

	// Add all found elements to octree
	ProcessPendingOctreeUpdates();
}

void UNavigationSystemV1::DestroyNavOctree()
{
	DefaultOctreeController.Reset();
}

void UNavigationSystemV1::FindElementsInNavOctree(const FBox& QueryBox, TArray<FNavigationOctreeElement>& Elements)
{
	FNavigationDataHandler(DefaultOctreeController, DefaultDirtyAreasController).FindElementsInNavOctree(QueryBox, Elements);
}

void UNavigationSystemV1::ProcessPendingOctreeUpdates()
{
	FNavigationDataHandler(DefaultOctreeController, DefaultDirtyAreasController).ProcessPendingOctreeUpdates();
}

void UNavigationSystemV1::OnComponentRegistered(UActorComponent* Comp)
{
	RegisterComponentToNavOctree(Comp);
}

void UNavigationSystemV1::OnComponentUnregistered(UActorComponent* Comp)
{
	UnregisterComponentToNavOctree(Comp);
}

void UNavigationSystemV1::RegisterComponentToNavOctree(UActorComponent* Comp)
{
	if (Comp == nullptr)
	{
		return;
	}

	if (INavRelevantInterface* NavInterface = dynamic_cast<INavRelevantInterface*>(Comp))
	{
		// UE: OwnerActor->IsComponentRelevantForNavigation(Comp) 후 UNavigationObjectRepository를 거쳐 등록된다
		if (NavInterface->IsNavigationRelevant())
		{
			FNavigationDataHandler(DefaultOctreeController, DefaultDirtyAreasController).RegisterElementWithNavOctree(FNavigationElement::CreateFromNavRelevantInterface(*NavInterface));
		}
	}
}

bool UNavigationSystemV1::ShouldUpdateNavOctreeOnComponentChange() const
{
	// UE: (bUpdateNavOctreeOnComponentChange && !bStaticRuntimeNavigation) || (GIsEditor && !GIsPlayInEditorWorld)
	// 게임 중 NavMesh를 다시 만들지 않는(Static) 설정이면 게임 월드에서는 옥트리를 고칠 이유가 없다.
	// 에디터 월드에서는 다음 Build를 위해 항상 최신으로 둔다.
	return (bUpdateNavOctreeOnComponentChange && !bStaticRuntimeNavigation) || IsEditorWorld();
}

bool UNavigationSystemV1::IsEditorWorld() const
{
	const UWorld* World = Cast<UWorld>(GetOuter());
	return World && World->GetWorldType() == EWorldType::Editor;
}

void UNavigationSystemV1::UpdateComponentInNavOctree(UActorComponent& Comp)
{
	if (ShouldUpdateNavOctreeOnComponentChange() == false)
	{
		return;
	}

	// 원래 내비에 들어가 있던 컴포넌트(캐시)
	if (Comp.bNavigationRelevant)
	{
		INavRelevantInterface* NavRelevantInterface = dynamic_cast<INavRelevantInterface*>(&Comp);
		if (NavRelevantInterface && NavRelevantInterface->IsNavigationRelevant())
		{
			// 새 바운드 · 변환으로 요소를 다시 만들어, 해제 후 다시 등록한다
			const TSharedPtr<const FNavigationElement> UpdatedElement = FNavigationElement::CreateFromNavRelevantInterface(*NavRelevantInterface);
			FNavigationDataHandler(DefaultOctreeController, DefaultDirtyAreasController).UpdateNavOctreeElement(UpdatedElement->GetHandle(), UpdatedElement, FNavigationOctreeController::OctreeUpdate_Default);
		}
		else
		{
			UnregisterComponentToNavOctree(&Comp);
		}
	}
	else if (Comp.CanEverAffectNavigation())
	{
		// could have been relevant before and now it isn't. Need to check if there's an octree element ID for it
		UnregisterComponentToNavOctree(&Comp);
	}
}

void UNavigationSystemV1::UnregisterComponentToNavOctree(UActorComponent* Comp)
{
	if (Comp == nullptr)
	{
		return;
	}

	// 컴포넌트 하나 = 요소 하나이므로 하위 요소 ID 없이 핸들을 만든다. 대기 중인 요청을 무효로 하고, 옥트리에 있으면 뺀다.
	FNavigationDataHandler(DefaultOctreeController, DefaultDirtyAreasController).UnregisterElementWithNavOctree(FNavigationElementHandle(Comp));
}

// ---------------------------------------------------------------------------
// 내비게이션 영역
// ---------------------------------------------------------------------------

static FNavigationBoundsUpdateRequest MakeBoundsRequest(ANavMeshBoundsVolume* NavVolume, FNavigationBoundsUpdateRequest::Type Type)
{
	FNavigationBoundsUpdateRequest Request;
	Request.NavBounds.UniqueID = NavVolume->GetUUID();
	Request.NavBounds.AreaBox = NavVolume->GetBounds();
	Request.UpdateRequest = Type;
	return Request;
}

void UNavigationSystemV1::OnNavigationBoundsAdded(ANavMeshBoundsVolume* NavVolume)
{
	if (NavVolume)
	{
		AddNavigationBoundsUpdateRequest(MakeBoundsRequest(NavVolume, FNavigationBoundsUpdateRequest::Added));
	}
}

void UNavigationSystemV1::OnNavigationBoundsRemoved(ANavMeshBoundsVolume* NavVolume)
{
	if (NavVolume)
	{
		AddNavigationBoundsUpdateRequest(MakeBoundsRequest(NavVolume, FNavigationBoundsUpdateRequest::Removed));
	}
}

void UNavigationSystemV1::OnNavigationBoundsUpdated(ANavMeshBoundsVolume* NavVolume)
{
	if (NavVolume)
	{
		AddNavigationBoundsUpdateRequest(MakeBoundsRequest(NavVolume, FNavigationBoundsUpdateRequest::Updated));
	}
}

void UNavigationSystemV1::AddNavigationBoundsUpdateRequest(const FNavigationBoundsUpdateRequest& UpdateRequest)
{
	// 같은 볼륨의 요청이 이미 대기 중이면 마지막 요청으로 덮어쓴다 (드래그 중 매 프레임 이동해도 한 번만 처리)
	for (FNavigationBoundsUpdateRequest& Pending : PendingNavBoundsUpdates)
	{
		if (Pending.NavBounds.UniqueID == UpdateRequest.NavBounds.UniqueID)
		{
			Pending = UpdateRequest;
			return;
		}
	}

	PendingNavBoundsUpdates.Add(UpdateRequest);
}

void UNavigationSystemV1::PerformNavigationBoundsUpdate(const TArray<FNavigationBoundsUpdateRequest>& UpdateRequests)
{
	bool bChanged = false;

	for (const FNavigationBoundsUpdateRequest& Request : UpdateRequests)
	{
		int32 ExistingIndex = INDEX_NONE;
		for (int32 i = 0; i < RegisteredNavBounds.Num(); ++i)
		{
			if (RegisteredNavBounds[i].UniqueID == Request.NavBounds.UniqueID)
			{
				ExistingIndex = i;
				break;
			}
		}

		if (Request.UpdateRequest == FNavigationBoundsUpdateRequest::Removed)
		{
			if (ExistingIndex != INDEX_NONE)
			{
				RegisteredNavBounds.RemoveAt(ExistingIndex);
				bChanged = true;
			}
		}
		else if (ExistingIndex != INDEX_NONE)
		{
			RegisteredNavBounds[ExistingIndex] = Request.NavBounds;
			bChanged = true;
		}
		else
		{
			RegisteredNavBounds.Add(Request.NavBounds);
			bChanged = true;
		}
	}

	// UE는 내비 데이터마다 OnNavigationBoundsChanged()를 불러 바뀐 영역만 dirty로 표시한다.
	// Kurisu는 영역이 바뀌면 전체를 다시 만든다 (타일 격자와 dtNavMesh 크기가 영역에 맞춰져 있기 때문).
	if (bChanged)
	{
		RequestFullRebuild();
	}
}

// ---------------------------------------------------------------------------
// 내비 데이터
// ---------------------------------------------------------------------------

void UNavigationSystemV1::RegisterNavData(ANavigationData* NavData)
{
	if (NavData == nullptr || NavDataSet.Contains(NavData))
	{
		return;
	}

	NavDataSet.Add(NavData);
	if (MainNavData == nullptr)
	{
		MainNavData = NavData;
	}

	// 새로 들어온 데이터는 비어 있으므로 한 번 만든다 (씬 로드 · PIE 시작 · 처음 생성)
	RequestFullRebuild();
}

void UNavigationSystemV1::UnregisterNavData(ANavigationData* NavData)
{
	NavDataSet.Remove(NavData);
	if (MainNavData == NavData)
	{
		MainNavData = NavDataSet.Num() > 0 ? NavDataSet[0] : nullptr;
	}
}

// ---------------------------------------------------------------------------
// 경로 질의
// ---------------------------------------------------------------------------

FPathFindingResult UNavigationSystemV1::FindPathSync(FPathFindingQuery Query) const
{
	if (Query.NavData == nullptr)
	{
		Query.NavData = MainNavData;
	}
	if (Query.NavData == nullptr)
	{
		return FPathFindingResult(ENavigationQueryResult::Error);
	}
	return Query.NavData->FindPath(Query);
}

void UNavigationSystemV1::OnNavigationGenerationFinished(ANavigationData& NavData)
{
	UWorld* World = Cast<UWorld>(GetOuter());
	for (TObjectIterator<ANavigationTestingActor> It; It; ++It)
	{
		ANavigationTestingActor* TestingActor = *It;
		if (TestingActor && TestingActor->GetWorld() == World)
		{
			TestingActor->OnNavigationGenerationFinished(NavData);
		}
	}
}

void UNavigationSystemV1::SpawnMissingNavigationData()
{
	if (RegisteredNavBounds.Num() == 0 || NavDataSet.Num() > 0)
	{
		return;
	}

	UWorld* World = Cast<UWorld>(GetOuter());
	if (World == nullptr)
	{
		return;
	}

	// UE: 지원하는 에이전트마다 NavDataClass(ARecastNavMesh)를 만든다. Kurisu는 에이전트 하나다.
	// 만든 액터는 PostRegisterAllComponents에서 RegisterNavData를 부른다.
	World->SpawnActor(ARecastNavMesh::StaticClass(), FName("RecastNavMesh-Default"));
}
