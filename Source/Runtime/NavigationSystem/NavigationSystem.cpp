#include "EnginePCH.h"
#include "NavigationSystem.h"
#include "NavigationDataHandler.h"
#include "NavigationElement.h"
#include "RecastGeometryExport.h"
#include "Components/ActorComponent.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "UObject/Casts.h"

// UE: static 설정값. Kurisu는 게임 중 NavMesh 재생성(런타임 생성)이 아직 없으므로 정적 내비게이션으로 둔다.
bool UNavigationSystemV1::bUpdateNavOctreeOnComponentChange = true;
bool UNavigationSystemV1::bStaticRuntimeNavigation = true;

void UNavigationSystemV1::Tick(float DeltaSeconds)
{
	if (DefaultOctreeController.PendingUpdates.Num() > 0)
	{
		FNavigationDataHandler(DefaultOctreeController).ProcessPendingOctreeUpdates();
	}
}

void UNavigationSystemV1::InitializeForWorld(UWorld& World)
{
	// UE는 옥트리가 필요한 내비 데이터가 있을 때만(RequiresNavOctree) 만든다. 지금은 항상 만든다.
	ConditionalPopulateNavOctree();
	for (const ULevel* Level : World.GetLevels())
		for (const AActor* Actor : Level->GetActors())
			for (UActorComponent* Component : Actor->GetComponents())
				if (Component->IsRegistered() && Component->bNavigationRelevant)
					OnComponentRegistered(Component);

	ProcessPendingOctreeUpdates();
}

void UNavigationSystemV1::CleanUp()
{
	DestroyNavOctree();
}

void UNavigationSystemV1::ConditionalPopulateNavOctree()
{
	// UE: 내비 바운드 볼륨이 있으면 그 중심 · 크기로, 없으면 원점 · 반 크기 64000으로 만든다.
	// Kurisu에는 바운드 볼륨이 없으므로 기본값을 쓴다. 루트 밖 물체도 루트 노드에 담기므로 빠지지는 않는다.
	FNavigationDataHandler(DefaultOctreeController).ConstructNavOctree(FVector(0, 0, 0), 64000.f);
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
	FNavigationDataHandler(DefaultOctreeController).FindElementsInNavOctree(QueryBox, Elements);
}

void UNavigationSystemV1::ProcessPendingOctreeUpdates()
{
	FNavigationDataHandler(DefaultOctreeController).ProcessPendingOctreeUpdates();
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
			FNavigationDataHandler(DefaultOctreeController).RegisterElementWithNavOctree(FNavigationElement::CreateFromNavRelevantInterface(*NavInterface));
		}
	}
}

bool UNavigationSystemV1::ShouldUpdateNavOctreeOnComponentChange() const
{
	// UE: (bUpdateNavOctreeOnComponentChange && !bStaticRuntimeNavigation) || (GIsEditor && !GIsPlayInEditorWorld)
	// 게임 중 NavMesh를 다시 만들지 않는(Static) 설정이면 게임 월드에서는 옥트리를 고칠 이유가 없다.
	// 에디터 월드에서는 다음 Build를 위해 항상 최신으로 둔다.
	const UWorld* World = Cast<UWorld>(GetOuter());
	const bool bEditorWorld = World && World->GetWorldType() == EWorldType::Editor;
	return (bUpdateNavOctreeOnComponentChange && !bStaticRuntimeNavigation) || bEditorWorld;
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
			FNavigationDataHandler(DefaultOctreeController).UpdateNavOctreeElement(UpdatedElement->GetHandle(), UpdatedElement, FNavigationOctreeController::OctreeUpdate_Default);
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
	FNavigationDataHandler(DefaultOctreeController).UnregisterElementWithNavOctree(FNavigationElementHandle(Comp));
}
