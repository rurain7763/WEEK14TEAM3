#include "EnginePCH.h"
#include "NavMeshRenderingComponent.h"
#include "RecastNavMesh.h"
#include "Asset/AssetManager.h"
#include "Engine/Scene.h"
#include "Render/LineBatcher.h"
#include "Render/Material.h"
#include "Render/Mesh.h"
#include "Render/RenderCommand.h"
#include "UObject/Casts.h"
#include "UObject/UObjectIterator.h"

// ---------------------------------------------------------------------------
// UNavMeshRenderingComponent
// ---------------------------------------------------------------------------

UNavMeshRenderingComponent::UNavMeshRenderingComponent()
{
	bCastShadow = false;
	bReceiveShadow = false;
	bReceivesDecals = false;
	BodyInstance.SetCollisionProfileName(FName("NoCollision"));
	// 자기 그림이 NavMesh 지오메트리로 들어가면 안 된다
	SetCanEverAffectNavigation(false);
}

FPrimitiveSceneProxy* UNavMeshRenderingComponent::CreateSceneProxy()
{
	return new FNavMeshSceneProxy(this);
}

void UNavMeshRenderingComponent::GatherData()
{
	DebugGeometry.Clear();
	if (const ARecastNavMesh* NavMesh = Cast<ARecastNavMesh>(GetOwner()))
	{
		NavMesh->GetDebugGeometry(DebugGeometry);
	}
}

void DrawNavMeshDebugLines(UWorld* World, FLineBatcher* LineBatcher)
{
	if (!World || !LineBatcher)
	{
		return;
	}

	// UE 기본 색: 다각형 경계는 옅게, 걸을 수 있는 영역의 바깥 경계는 진하게
	const FVector4 PolyEdgeColor(0.0f, 0.35f, 0.08f, 1.f);
	const FVector4 NavMeshEdgeColor(0.05f, 0.9f, 0.25f, 1.f);

	for (TObjectIterator<UNavMeshRenderingComponent> It; It; ++It)
	{
		const UNavMeshRenderingComponent* Comp = *It;
		if (!Comp || Comp->GetWorld() != World || !Comp->IsRegistered())
		{
			continue;
		}

		const FRecastDebugGeometry& Geometry = Comp->GetDebugGeometry();
		for (int32 i = 0; i + 1 < Geometry.PolyEdges.Num(); i += 2)
		{
			LineBatcher->AddLine(Geometry.PolyEdges[i], Geometry.PolyEdges[i + 1], PolyEdgeColor);
		}
		for (int32 i = 0; i + 1 < Geometry.NavMeshEdges.Num(); i += 2)
		{
			LineBatcher->AddLine(Geometry.NavMeshEdges[i], Geometry.NavMeshEdges[i + 1], NavMeshEdgeColor);
		}
	}
}

// ---------------------------------------------------------------------------
// FNavMeshSceneProxy
// ---------------------------------------------------------------------------

FNavMeshSceneProxy::FNavMeshSceneProxy(UNavMeshRenderingComponent* InComponent)
    : FPrimitiveSceneProxy(InComponent)
{
	bCastsShadow = false;
	bReceiveShadow = false;
	bReceivesDecals = false;
}

FNavMeshSceneProxy::~FNavMeshSceneProxy()
{
	ReleaseDebugMesh();
}

UMaterial* FNavMeshSceneProxy::GetNavMeshMaterial()
{
	// 반투명 메시 머티리얼을 복제해 색만 바꾼다. 모든 NavMesh 프록시가 함께 쓴다.
	static UMaterial* NavMeshMaterial = nullptr;
	if (NavMeshMaterial == nullptr)
	{
		if (const UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("ParticleMeshTranslucent"))
		{
			NavMeshMaterial = UMaterial::CreateInstance(Base);
			NavMeshMaterial->BaseColor = FVector4(0.1f, 0.85f, 0.25f, 0.45f);
			// 바닥보다 DrawOffset(10cm)만 떠 있어 멀리서는 깊이 정밀도가 모자라 바닥과 섞인다(z-fighting). 깊이를 앞으로 당긴다.
			NavMeshMaterial->RasterizerOverride = ERasterizerState::SolidBackDepthBias;
		}
	}
	return NavMeshMaterial;
}

void FNavMeshSceneProxy::ReleaseDebugMesh()
{
	RenderState.reset();
	if (Mesh)
	{
		UStaticMesh* OldMesh = Mesh;
		Mesh = nullptr;
		OldMesh->UnregisterProxy(this);
		delete OldMesh;
	}
}

void FNavMeshSceneProxy::UpdateRenderState()
{
	ReleaseDebugMesh();
	UpdateCommonFlags();

	UNavMeshRenderingComponent* NavComponent = static_cast<UNavMeshRenderingComponent*>(Component);
	NavComponent->GatherData();
	const FRecastDebugGeometry& Geometry = NavComponent->GetDebugGeometry();

	UMaterial* Material = GetNavMeshMaterial();
	if (Geometry.MeshIndices.Num() == 0 || Material == nullptr)
	{
		if (Scene)
		{
			Scene->MarkDirty(this);
		}
		return;
	}

	// 디테일 삼각형으로 메시 데이터를 만든다. 위를 향하는 면만 보이도록 감김을 맞춘다 (뒷면은 컬링된다).
	FStaticMeshData MeshData;
	MeshData.Vertices.Reserve(Geometry.MeshVerts.Num());
	MeshData.Indices.Reserve(Geometry.MeshIndices.Num());
	for (int32 i = 0; i + 2 < Geometry.MeshIndices.Num(); i += 3)
	{
		const FVector& A = Geometry.MeshVerts[Geometry.MeshIndices[i]];
		FVector B = Geometry.MeshVerts[Geometry.MeshIndices[i + 1]];
		FVector C = Geometry.MeshVerts[Geometry.MeshIndices[i + 2]];

		// Kurisu 메시는 (B - A) x (C - A)가 바깥(앞면)을 향한다
		if (FVector::Cross(B - A, C - A).Z < 0.f)
		{
			std::swap(B, C);
		}

		for (const FVector& Position : {A, B, C})
		{
			FVertex Vertex;
			Vertex.Position = Position;
			Vertex.Normal = FVector(0.f, 0.f, 1.f);
			MeshData.Indices.Add(static_cast<uint32>(MeshData.Vertices.Num()));
			MeshData.Vertices.Add(Vertex);
		}
	}
	MeshData.RecalculateAABB();

	FStaticMeshSection Section;
	Section.StartIndex = 0;
	Section.IndexCount = static_cast<uint32>(MeshData.Indices.Num());
	MeshData.Sections.Add(Section);
	FStaticMaterialSlot Slot;
	Slot.Name = "NavMesh";
	MeshData.MaterialSlots.Add(Slot);

	TUniquePtr<FVertexBuffer> VertexBuffer = RenderCommand::CreateStaticVertexBuffer(MeshData.Vertices.GetData(), sizeof(FVertex) * static_cast<uint32>(MeshData.Vertices.Num()), sizeof(FVertex));
	TUniquePtr<FIndexBuffer> IndexBuffer = RenderCommand::CreateStaticIndexBuffer(MeshData.Indices.GetData(), static_cast<uint32>(MeshData.Indices.Num()));
	if (!VertexBuffer || !IndexBuffer)
	{
		return;
	}

	UStaticMesh* DebugMesh = NewObject<UStaticMesh>();
	DebugMesh->MeshData = std::move(MeshData);
	DebugMesh->VertexBuffer = std::move(VertexBuffer);
	DebugMesh->IndexBuffer = std::move(IndexBuffer);
	DebugMesh->Materials.Add(Material);
	DebugMesh->RebuildRenderData();

	Mesh = DebugMesh;
	Mesh->RegisterProxy(this);
	RenderState = Mesh->GetRenderState(std::vector<UMaterial*>{Material});

	// 바운드가 바뀌었으니 컬링용 바운드를 다시 계산하게 한다
	if (Scene)
	{
		Scene->MarkDirty(this);
	}
}
