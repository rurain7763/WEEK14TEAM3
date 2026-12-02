#pragma once

#include "Components/PrimitiveComponent.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "RecastNavMesh.h"
#include "NavMeshRenderingComponent.generated.h"

class FLineBatcher;
class UWorld;
class UMaterial;

// 에디터 뷰포트가 부른다: NavMesh 다각형 변을 선으로 그린다 (Show → Navigation / P 키가 켜져 있을 때)
void DrawNavMeshDebugLines(UWorld* World, FLineBatcher* LineBatcher);

// UE: NavigationSystem/Public/NavMesh/NavMeshRenderingComponent.h
// ARecastNavMesh의 디버그 그리기 컴포넌트. 씬 프록시(FNavMeshSceneProxy)가 다각형 면을 반투명으로 그린다.
// UE 프록시는 선도 함께 그리지만, Kurisu 프록시는 메시만 그릴 수 있어 선은 뷰포트의 LineBatcher가 그린다.
UCLASS()
class UNavMeshRenderingComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UNavMeshRenderingComponent();

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	// 그리기 메시의 AABB가 NavMesh 전체를 덮으므로, 이동 스윕에 들어가면 그 안의 캐릭터가 전혀 움직이지 못한다
	virtual bool BlocksCPUSweep() const override { return false; }

	// 소유한 ARecastNavMesh에서 그리기용 지오메트리를 새로 모은다 (UE: FNavMeshSceneProxyData::GatherData)
	void GatherData();

	const FRecastDebugGeometry& GetDebugGeometry() const { return DebugGeometry; }

private:
	// 프록시가 면을, 뷰포트가 선을 그릴 때 함께 쓰는 마지막 결과
	FRecastDebugGeometry DebugGeometry;
};

// UE: FNavMeshSceneProxy. 모은 디테일 삼각형으로 메시를 만들어 반투명 패스에 넘긴다.
// NavMesh가 다시 빌드되면 컴포넌트의 MarkRenderStateDirty → UpdateRenderState에서 메시를 새로 만든다.
class FNavMeshSceneProxy : public FPrimitiveSceneProxy
{
public:
	explicit FNavMeshSceneProxy(UNavMeshRenderingComponent* InComponent);
	virtual ~FNavMeshSceneProxy() override;

	virtual void UpdateRenderState() override;

	// UE: GetViewRelevance의 EngineShowFlags.Navigation
	virtual bool IsShownInView(const FViewContext& View) const override { return View.bShowNavigation; }

private:
	void ReleaseDebugMesh();

	static UMaterial* GetNavMeshMaterial();
};
