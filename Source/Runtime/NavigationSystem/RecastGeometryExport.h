#pragma once

#include "Math/Vector.h"
#include "Math/Transform.h"
#include "Containers/Array.h"
#include <Core/EngineString.h>

struct FNavigationRelevantData;
struct FNavigationElement;

// UE: Engine/Public/AI/NavigationSystemHelpers.h
// 컴포넌트가 자기 삼각형을 넘기는 창구. 받는 쪽(Recast)이 어떤 형식으로 쌓을지는 몰라도 된다.
struct FNavigableGeometryExport
{
	virtual ~FNavigableGeometryExport() = default;
	virtual void ExportCustomMesh(const FVector* VertexBuffer, int32 NumVerts, const int32* IndexBuffer, int32 NumIndices, const FTransform& LocalToWorld) = 0;
};

// UE: NavigationSystem/Public/NavMesh/RecastGeometryExport.h
// ExportElementGeometry() 안에서만 사는 임시 작업 버퍼. 결과는 Data(FNavigationRelevantData)에 복사된다.
struct FRecastGeometryExport : public FNavigableGeometryExport
{
	FRecastGeometryExport(FNavigationRelevantData& InData);

	TArray<float> VertexBuffer; // x,y,z 반복. ConvertVertexBufferToRecast() 전엔 엔진 좌표, 후엔 Recast 좌표
	TArray<int32> IndexBuffer;  // 삼각형마다 3개
	FNavigationRelevantData* Data;
	// FWalkableSlopeOverride SlopeOverride;

	/** Collects the collision information from a navigation element and stores it into the FNavigationRelevantData's CollisionData. */
	static void ExportElementGeometry(const FNavigationElement& InElement, FNavigationRelevantData& OutData);

	/** Export a custom mesh into the Vertex and Index buffer.*/
	virtual void ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FTransform& LocalToWorld) override;

	/** Convert the vertices in VertexBuffer from Unreal to Recast coordinates. */
	void ConvertVertexBufferToRecast();

	/** Store the collision data into the FNavigationRelevantData's CollisionData. */
	void StoreCollisionCache();

private:
	FString GetDataOwnerName() const;
};
