#pragma once

#include "Math/Frustum.h"
#include "Render/MeshRenderData.h"
#include "Render/RenderPacket.h"

class FScene;
class UPrimitiveComponent;
class UStaticMesh;
class UMaterial;
class FRenderQueue;
struct FViewContext;

class FPrimitiveSceneProxy
{
public:
	explicit FPrimitiveSceneProxy(UPrimitiveComponent* InComponent);

	virtual ~FPrimitiveSceneProxy();
	virtual void UpdateRenderState();

	virtual bool HasDynamicMeshElements() const { return false; }

	// 뷰의 표시 플래그로 이 프록시를 그릴지 (UE: GetViewRelevance의 bDrawRelevance). 기본은 항상 그린다.
	virtual bool IsShownInView(const FViewContext& View) const { return true; }
	virtual void GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View);

	bool IsSkinned() const { return bSkinned; }
	bool IsParticleSystem() const { return bParticleSystem; }

	void UpdateTransform();
	void OnMeshRenderDataChanged();
	void OnMeshDestroyed();

	UPrimitiveComponent* GetComponent() const { return Component; }
	const FAABB& GetBounds() const { return Bounds; }
	const FMatrix& GetLocalToWorld() const { return LocalToWorld; }
	const FMatrix& GetWorldToLocal() const { return WorldToLocal; }
	UStaticMesh* GetMesh() const { return Mesh; }
	bool IsVisible() const { return bVisible; }
	bool IsShown(bool bGameView) const { return bVisible && !(bGameView && bHiddenInGame); }
	const FMeshRenderState* GetRenderState() const { return RenderState.get(); }
	const FCachedMeshSection& GetSection(uint32 Index) const { return RenderState->Sections[Index]; }
	FScene* GetScene() const { return Scene; }

	void SetCastShadow(bool NewValue);
	void SetReceiveShadow(bool NewValue);

	bool bCastsShadow = true;
	bool bReceiveShadow = true;
	bool bReceivesDecals = true;

protected:
	FScene* Scene = nullptr;

	UPrimitiveComponent* Component = nullptr;
	UStaticMesh* Mesh = nullptr;

	bool bSkinned = false;
	bool bParticleSystem = false;
	TSharedPtr<const FMeshRenderState> RenderState;
	void UpdateCommonFlags();

private:
	friend class FScene;

	FMatrix LocalToWorld;
	FMatrix WorldToLocal;
	FAABB Bounds;
	int32 PackedIndex = INDEX_NONE;
	bool bQueuedForUpdate = false;
	bool bRenderStateQueued = false;
	bool bVisible = true;
	bool bHiddenInGame = false;
};
