#include "EnginePCH.h"
#include "StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/RenderCommand.h"

#include "Engine/PrimitiveSceneProxy.h"
#include "NavigationSystem/RecastGeometryExport.h"

// StaticMesh 컴포넌트를 초기화한다.
UStaticMeshComponent::UStaticMeshComponent()
{
	StaticMesh = UAssetManager::GetAssetByPath<UStaticMesh>("Cube");
	bHasCustomNavigableGeometry = EHasCustomNavigableGeometry::Yes;
}

bool UStaticMeshComponent::DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const
{
	const FStaticMeshData* MeshData = GetMeshData();
	if (MeshData == nullptr || MeshData->Vertices.Num() == 0 || MeshData->Indices.Num() == 0)
	{
		return false;
	}

	// 렌더 정점(FVertex)에서 위치만, uint32 인덱스는 int32로 옮긴다
	TArray<FVector> Positions;
	Positions.Reserve(MeshData->Vertices.Num());
	for (const FVertex& Vertex : MeshData->Vertices)
	{
		Positions.Add(Vertex.Position);
	}

	TArray<int32> Indices;
	Indices.Reserve(MeshData->Indices.Num());
	for (const uint32 Index : MeshData->Indices)
	{
		Indices.Add(static_cast<int32>(Index));
	}

	GeomExport.ExportCustomMesh(Positions.GetData(), Positions.Num(), Indices.GetData(), Indices.Num(), GetNavigableGeometryTransform());

	// 기본 지오메트리(충돌 형상) export는 하지 않는다
	return false;
}

bool UStaticMeshComponent::IsNavigationRelevant() const
{
	// 에디터 시각화 아이콘은 월드 지오메트리가 아니다
	return StaticMesh != nullptr && !bEditorIcon && Super::IsNavigationRelevant();
}

UStaticMeshComponent::~UStaticMeshComponent()
{
	DestroyPhysicsState();
}
UBodySetup* UStaticMeshComponent::GetBodySetup() const
{
	return StaticMesh && !bEditorIcon ? StaticMesh->GetBodySetup() : nullptr;
}
void UStaticMeshComponent::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);
	if (Property.Name == "StaticMesh")
	{
		MarkRenderStateDirty();
		RecreatePhysicsState();
		// 메시가 바뀌면 내보낼 삼각형과 바운드가 달라진다
		UpdateNavigationRelevancy();
	}
}

// 부모 컴포넌트의 프레임 갱신을 호출한다.
void UStaticMeshComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
}

void UStaticMeshComponent::SetStaticMesh(UStaticMesh* InStaticMesh)
{
	if (StaticMesh == InStaticMesh)
		return;

	StaticMesh = InStaticMesh;
	ApplyDefaultCollision();
	ClearOverrideMaterials();
	MarkRenderStateDirty();
	OnTransformDirty();
	RecreatePhysicsState();
	// 메시가 바뀌면 내보낼 삼각형과 바운드가 달라진다
	UpdateNavigationRelevancy();
}

int32 UStaticMeshComponent::GetNumMaterials() const
{
	return StaticMesh ? static_cast<int32>(StaticMesh->GetMeshData().MaterialSlots.Num()) : 0;
}

FString UStaticMeshComponent::GetMaterialSlotName(int32 SlotIndex) const
{
	if (!StaticMesh || SlotIndex < 0 || SlotIndex >= GetNumMaterials())
		return FString();
	return StaticMesh->GetMeshData().MaterialSlots[SlotIndex].Name;
}

UMaterial* UStaticMeshComponent::GetDefaultMaterial(int32 SlotIndex) const
{
	return StaticMesh ? StaticMesh->GetMaterial(static_cast<uint32>(SlotIndex)) : nullptr;
}

void UStaticMeshComponent::SubmitToRenderQueue(FRenderQueue& RenderQueue, const FViewContext& ViewContext)
{
	if (!StaticMesh)
		return;

	const FPrimitiveSceneProxy* Proxy = GetSceneProxy();
	if (!StaticMesh || !Proxy)
		return;
	const FMeshRenderState* State = Proxy->GetRenderState();
	if (!State)
		return;
	for (int32 I = 0; I < State->Sections.Num(); ++I)
	{
		const FCachedMeshSection& Section = State->Sections[I];
		FRenderPacket& Packet = RenderQueue.AddDefaulted_GetRef();
		Packet.Proxy = Proxy;
		Packet.Mesh = StaticMesh;
		Packet.Material = Section.Material;
		Packet.StartIndex = Section.StartIndex;
		Packet.IndexCount = Section.IndexCount;
	}
}
/*
// Section별 Material·Texture와 인덱스 범위를 보존해 패킷을 제출한다.
void UStaticMeshComponent::SubmitToRenderQueue(TQueue<FRenderPacket>& RenderQueue)
{
    if (!StaticMesh)
        return;

    const FStaticMeshData& MeshData = StaticMesh->GetMeshData();

    for (const FStaticMeshSection& Section : MeshData.Sections)
    {
        // 슬롯마다 덮어쓰기가 있으면 그것, 없으면 메시(OBJ/MTL)의 기본 머티리얼
        UMaterial* SectionMaterial = GetMaterial(static_cast<int32>(Section.MaterialSlotIndex));
        if (!SectionMaterial)
            continue;

        FRenderPacket rp;
        rp.mesh = StaticMesh;
        rp.model = GetWorldMatrix();
        rp.StartIndex = Section.StartIndex;
        rp.IndexCount = Section.IndexCount;
        rp.material = SectionMaterial;

        RenderQueue.Enqueue(rp);
    }
}
*/
