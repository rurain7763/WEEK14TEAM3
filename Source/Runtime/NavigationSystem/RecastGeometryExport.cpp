#include "EnginePCH.h"
#include "RecastGeometryExport.h"
#include "Math/Box.h"
#include "NavigationRelevantData.h"
#include "NavigationElement.h"
#include "NavMesh/RecastNavMeshGenerator.h"
#include <Core/EngineString.h>
#include <Core/EngineLog.h>
#include <cstring>
#include <climits>

// UE는 이 namespace와 FRecastGeometryExport 멤버를 RecastNavMeshGenerator.cpp 한 파일에 둔다.
// 멤버 함수는 입력 검사만 하고, 실제 작업은 버퍼 참조를 받는 이 함수들이 한다.
namespace RecastGeometryExport
{
	static void StoreCollisionCache(FRecastGeometryExport& GeomExport)
	{
		const int32 NumFaces = GeomExport.IndexBuffer.Num() / 3;
		const int32 NumVerts = GeomExport.VertexBuffer.Num() / 3;

		if (NumFaces == 0 || NumVerts == 0)
		{
			GeomExport.Data->CollisionData.Empty();
			return;
		}

		FRecastGeometryCache::FHeader HeaderInfo;
		HeaderInfo.NumFaces = NumFaces;
		HeaderInfo.NumVerts = NumVerts;

		// allocate memory
		constexpr int32 HeaderSize = sizeof(FRecastGeometryCache);
		const int64 CoordsSize = sizeof(float) * 3 * static_cast<int64>(NumVerts);
		const int64 IndicesSize = sizeof(int32) * 3 * static_cast<int64>(NumFaces);
		const int64 CacheSize64 = HeaderSize + CoordsSize + IndicesSize;

		if (CacheSize64 > INT_MAX)
		{
			KRS_LOG(Warning, "StoreCollisionCache: Can't cache collision data (expected size would be {}).", CacheSize64);

			// Fill with a empty header
			HeaderInfo.Validation.DataSize = 0;
			HeaderInfo.NumFaces = 0;
			HeaderInfo.NumVerts = 0;

			GeomExport.Data->CollisionData.Empty(HeaderSize);
			GeomExport.Data->CollisionData.SetNum(HeaderSize);

			uint8* RawMemory = GeomExport.Data->CollisionData.GetData();
			FRecastGeometryCache* CacheMemory = (FRecastGeometryCache*)RawMemory;

			CacheMemory->Header = HeaderInfo;
			CacheMemory->Verts = nullptr;
			CacheMemory->Indices = nullptr;
			return;
		}

		const int32 CacheSize = (int32)CacheSize64;
		HeaderInfo.Validation.DataSize = CacheSize;

		// empty + add combo to allocate exact amount (without any overhead/slack)
		GeomExport.Data->CollisionData.Empty(CacheSize);
		GeomExport.Data->CollisionData.SetNum(CacheSize);

		// store collisions
		uint8* RawMemory = GeomExport.Data->CollisionData.GetData();
		FRecastGeometryCache* CacheMemory = (FRecastGeometryCache*)RawMemory;
		CacheMemory->Header = HeaderInfo;
		CacheMemory->Verts = nullptr;
		CacheMemory->Indices = nullptr;

		std::memcpy(RawMemory + HeaderSize, GeomExport.VertexBuffer.GetData(), CoordsSize);
		std::memcpy(RawMemory + HeaderSize + CoordsSize, GeomExport.IndexBuffer.GetData(), IndicesSize);
	}

	static void ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FTransform& LocalToWorld,
	                             TArray<float>& VertexBuffer, TArray<int32>& IndexBuffer, FBox& UnrealBounds)
	{
		if (NumVerts <= 0 || NumIndices <= 0)
		{
			return;
		}

		if (InVertices == nullptr || InIndices == nullptr)
		{
			return;
		}

		// 앞서 붙인 메시 뒤에 이어 붙이므로, 이 메시의 0번 정점은 버퍼의 VertOffset번 정점이다
		const int32 VertOffset = VertexBuffer.Num() / 3;
		VertexBuffer.Reserve(VertexBuffer.Num() + NumVerts * 3);
		IndexBuffer.Reserve(IndexBuffer.Num() + NumIndices);

		// Kurisu 메시는 UE와 감김 방향이 반대다 ((v1-v0)x(v2-v0)이 바깥을 향한다).
		// (-x, z, -y) 변환은 거울 변환이라 이 순서 그대로면 Recast에서 윗면 법선이 아래를 향해 걸을 수 없음이 된다.
		// 그래서 기본으로 인덱스 순서를 뒤집어 UE 메시와 같은 감김으로 맞춘다 (UE는 기본 {0,1,2}).
		// 음수 스케일(거울상)이면 감김이 한 번 더 뒤집히므로 원래 순서로 둔다.
		const bool bFlipCullMode = (LocalToWorld.GetDeterminant() < 0.f);
		const int32 IndexOrder[3] = {bFlipCullMode ? 0 : 2, 1, bFlipCullMode ? 2 : 0};

		// Add vertices
		for (int32 i = 0; i < NumVerts; ++i)
		{
			const FVector UnrealCoords = LocalToWorld.TransformPosition(InVertices[i]);
			UnrealBounds += UnrealCoords;

			VertexBuffer.Add(UnrealCoords.X);
			VertexBuffer.Add(UnrealCoords.Y);
			VertexBuffer.Add(UnrealCoords.Z);
		}

		// Add indices
		for (int32 i = 0; i < NumIndices; i += 3)
		{
			IndexBuffer.Add(InIndices[i + IndexOrder[0]] + VertOffset);
			IndexBuffer.Add(InIndices[i + IndexOrder[1]] + VertOffset);
			IndexBuffer.Add(InIndices[i + IndexOrder[2]] + VertOffset);
		}
	}

	static void ExportObject(const FNavigationElement& Element, FRecastGeometryExport& GeomExport)
	{
		const EHasCustomNavigableGeometry::Type GeometryExportType = Element.GetGeometryExportType();
		if (GeometryExportType == EHasCustomNavigableGeometry::DontExport)
		{
			return;
		}

		bool bDefaultGeometryExportRequired = true;
		if (GeometryExportType != EHasCustomNavigableGeometry::No)
		{
			// UE: CustomGeometryExportDelegate.ExecuteIfBound(...)
			// → INavRelevantInterface::DoCustomNavigableGeometryExport() → GeomExport.ExportCustomMesh()
			Element.CustomGeometryExportDelegate.Broadcast(Element, GeomExport, bDefaultGeometryExportRequired);
		}

		// UE는 여기서 bDefaultGeometryExportRequired이면 BodySetup 충돌 형상을 ExportRigidBodySetup()으로 내보낸다.
		// 과제는 LOD 0 렌더 메시를 쓰므로 컴포넌트가 커스텀 export로 직접 넘기고, 충돌 형상 export는 하지 않는다.
	}

	// Unreal (X 앞, Y 오른쪽, Z 위) → Recast (Y 위): (x, y, z) → (-x, z, -y)
	static void ConvertCoordDataToRecast(TArray<float>& Coords)
	{
		if (Coords.Num() == 0)
		{
			return;
		}

		float* CoordPtr = Coords.GetData();
		const int32 MaxIt = Coords.Num() / 3;
		for (int32 i = 0; i < MaxIt; i++)
		{
			CoordPtr[0] = -CoordPtr[0];

			const float TmpV = -CoordPtr[1];
			CoordPtr[1] = CoordPtr[2];
			CoordPtr[2] = TmpV;

			CoordPtr += 3;
		}
	}
} // namespace RecastGeometryExport

FRecastGeometryExport::FRecastGeometryExport(FNavigationRelevantData& InData)
    : Data(&InData)
{
	Data->Bounds = FBox(0);
}

void FRecastGeometryExport::ExportElementGeometry(const FNavigationElement& InElement, FNavigationRelevantData& OutData)
{
	FRecastGeometryExport GeomExport(OutData);
	RecastGeometryExport::ExportObject(InElement, GeomExport);               // 컴포넌트가 ExportCustomMesh()를 호출
	RecastGeometryExport::ConvertCoordDataToRecast(GeomExport.VertexBuffer); // Recast 좌표로 변환 (Bounds는 엔진 좌표 유지)
	RecastGeometryExport::StoreCollisionCache(GeomExport);                   // OutData.CollisionData에 바이트로 저장
}

void FRecastGeometryExport::ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FTransform& LocalToWorld)
{
	if (NumIndices % 3 != 0)
	{
		KRS_LOG(Warning, "ExportCustomMesh: InIndices doesn't represent a list of triangles. Skipping it [Data Owner: {}]", GetDataOwnerName());
		return;
	}

	RecastGeometryExport::ExportCustomMesh(InVertices, NumVerts, InIndices, NumIndices, LocalToWorld, VertexBuffer, IndexBuffer, Data->Bounds);
}

void FRecastGeometryExport::ConvertVertexBufferToRecast()
{
	if (VertexBuffer.Num() % 3 != 0)
	{
		KRS_LOG(Warning, "ConvertVertexBufferToRecast: try to convert a vertex buffer that doesn't contain a list of vertex triplets. Skipping it [Data Owner: {}]", GetDataOwnerName());
		return;
	}

	RecastGeometryExport::ConvertCoordDataToRecast(VertexBuffer);
}

void FRecastGeometryExport::StoreCollisionCache()
{
	RecastGeometryExport::StoreCollisionCache(*this);
}

FString FRecastGeometryExport::GetDataOwnerName() const
{
	return (Data && Data->SourceElement) ? Data->SourceElement->GetName() : FString("No Data");
}
