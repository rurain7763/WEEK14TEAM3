#include "EnginePCH.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeRender.h"
#include "Asset/AssetManager.h"
#include "Core/Misc/Paths.h"
#include "Render/ImageLoader.h"
#include "Render/Material.h"
#include "Render/Texture2D.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	constexpr int32 TestRawSize = 257;

	// 지형 텍스처 참조를 에셋 경로로 저장하고 로드할 때 다시 찾는다.
	void SerializeLandscapeTexture(FStructuredArchive::FSlot Slot, UTexture2D*& Texture)
	{
		FArchive& Ar = Slot.GetUnderlyingArchive();
		FString Path = Ar.IsSaving() && Texture ? Texture->GetPath() : FString{};
		Slot << Path;
		if (Ar.IsLoading())
		{
			Texture = Path.empty() ? nullptr : UAssetManager::GetAssetByPath<UTexture2D>(Path);
			if (!Texture && !Path.empty())
				Texture = UAssetManager::Get().LoadTexture(Path);
		}
	}
}

ALandscapeActor::ALandscapeActor()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>("RootComponent");
	SetRootComponent(Root);
	for (int32 Index = 0; Index < MaxLayerCount; ++Index)
		SetLayerName(Index, {});
}

void ALandscapeActor::Serialize(FStructuredArchive::FRecord Record)
{
	FArchive& Ar = Record.GetUnderlyingArchive();
	if (Ar.IsLoading())
	{
		// 스케일 값을 저장하지 않은 이전 씬에는 당시 기본값을 사용한다.
		SampleSpacing = MetersToWorld / QuadsPerChunk;
		HeightMapScale = 0.01f;
	}

	Super::Serialize(Record);

	if (auto HeightMapSlot = Record.TryEnterField("HeightMap", true))
	{
		int32 HeightMapNum = HeightMap.Num();

		auto HeightMapRecord = HeightMapSlot->EnterArray(HeightMapNum);
		if (Ar.IsLoading())
		{
			HeightMap.SetNum(HeightMapNum);
		}

		for (int32 i = 0; i < HeightMapNum; i++)
		{
			HeightMapRecord << HeightMap[i];
		}
	}

	if (auto SettingsSlot = Record.TryEnterField("LandscapeMaterialSettings", true))
	{
		auto Settings = SettingsSlot->EnterRecord();
		SerializeLandscapeTexture(Settings.EnterField("SplatMap"), SplatMaps[0]);

		// 예전 씬에는 두 번째 맵과 레이어 4~7의 값이 없다.
		if (Ar.IsLoading())
		{
			SplatMaps[1] = nullptr;
			for (int32 Index = 0; Index < MaxLayerCount; ++Index)
			{
				if (Index >= ChannelsPerWeightmap)
					Layers[Index] = FLandscapeLayer{};
				SetLayerName(Index, {});
			}
		}

		int32 LayerCount = MaxLayerCount;
		auto LayerArray = Settings.EnterArray("Layers", LayerCount);
		for (int32 Index = 0; Index < LayerCount; ++Index)
		{
			FLandscapeLayer ExtraLayer;
			FLandscapeLayer& Layer = Index < MaxLayerCount ? Layers[Index] : ExtraLayer;
			auto LayerRecord = LayerArray.EnterElement().EnterRecord();
			SerializeLandscapeTexture(LayerRecord.EnterField("Albedo"), Layer.AlbedoTexture);
			SerializeLandscapeTexture(LayerRecord.EnterField("Normal"), Layer.NormalTexture);
			LayerRecord << SA_VALUE("TileScale", Layer.TileScale);
			if (auto NameSlot = LayerRecord.TryEnterField("Name", true))
				*NameSlot << Layer.Name;
		}

		if (LayerCount > ChannelsPerWeightmap)
		{
			if (auto SecondMapSlot = Settings.TryEnterField("SplatMap2", true))
				SerializeLandscapeTexture(*SecondMapSlot, SplatMaps[1]);
		}

		if (Ar.IsLoading())
			SyncLandscapeMaterial();
	}
}

// 테스트 RAW에서 고정 크기의 16비트 높이 샘플을 읽는다.
bool ALandscapeActor::Import(const std::filesystem::path& InHeightMapPath)
{
	constexpr int32 SampleCount = TestRawSize * TestRawSize;
	constexpr auto ByteCount = static_cast<std::streamsize>(SampleCount * sizeof(uint16));
	std::ifstream File(FPaths::EngineDir() / InHeightMapPath, std::ios::binary | std::ios::ate);
	if (!File || File.tellg() != ByteCount)
		return false;

	TArray<uint16> Samples;
	Samples.SetNum(SampleCount);
	File.seekg(0);
	if (!File.read(reinterpret_cast<char*>(Samples.GetData()), ByteCount))
		return false;

	ApplyHeightMap(std::move(Samples), TestRawSize, TestRawSize);
	return true;
}

// PNG의 원본 크기와 높이 샘플을 지형에 적용한다.
bool ALandscapeActor::ImportHeightMapPng(const std::filesystem::path& InHeightMapPath)
{
	int32 Width = 0, Height = 0;
	TArray<uint16> Samples = ImageLoader::LoadGrayscale16Png(InHeightMapPath, Width, Height);
	if (Samples.IsEmpty())
		return false;

	ApplyHeightMap(std::move(Samples), Width, Height);
	return true;
}

// 검증된 높이 샘플을 저장하고 기존 지형 청크를 교체한다.
void ALandscapeActor::ApplyHeightMap(TArray<uint16>&& Samples, int32 Width, int32 Height)
{
	// DestroyComponent가 원본 컴포넌트 배열을 바꾸므로 복사본을 순회한다.
	const auto PreviousComponents = GetComponents();
	for (UActorComponent* Component : PreviousComponents)
	{
		if (Cast<ULandscapeComponent>(Component))
			DestroyComponent(Component);
	}

	HeightMap = std::move(Samples);
	HeightMapWidth = Width;
	HeightMapHeight = Height;

	LoadDefaultSplatTexturesIfAvailable();
	SyncLandscapeMaterial();
	Build();
}

// 지정한 SplatMap을 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetSplatMap(int32 MapIndex, UTexture2D* InSplatMap)
{
	if (MapIndex < 0 || MapIndex >= WeightmapCount)
		return;

	SplatMaps[MapIndex] = InSplatMap;
	SyncLandscapeMaterial();
}

// 레이어의 표시 이름을 바꾸고, 비어 있으면 슬롯 기본 이름을 사용한다.
void ALandscapeActor::SetLayerName(int32 LayerIndex, FString InName)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
		return;

	Layers[LayerIndex].Name = InName.empty() ? std::format("Layer {}", LayerIndex) : std::move(InName);
}

// 지정 레이어의 Albedo 텍스처를 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerAlbedo(int32 LayerIndex, UTexture2D* InAlbedo)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
	{
		return;
	}

	Layers[LayerIndex].AlbedoTexture = InAlbedo;
	SyncLandscapeMaterial();
}

// 지정 레이어의 노멀맵을 교체하고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerNormal(int32 LayerIndex, UTexture2D* InNormal)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
	{
		return;
	}
	Layers[LayerIndex].NormalTexture = InNormal;
	SyncLandscapeMaterial();
}

// 지정 레이어의 월드 타일 스케일을 바꾸고 머티리얼과 프록시를 동기화한다.
void ALandscapeActor::SetLayerTileScale(int32 LayerIndex, float InTileScale)
{
	if (LayerIndex < 0 || LayerIndex >= MaxLayerCount)
	{
		return;
	}

	Layers[LayerIndex].TileScale = InTileScale;
	SyncLandscapeMaterial();
}

// 선택한 레이어를 미리 보거나 미리보기를 끄고 청크에 반영한다.
void ALandscapeActor::SetWeightDebugLayerIndex(int32 LayerIndex)
{
	if (LayerIndex < INDEX_NONE || LayerIndex >= MaxLayerCount || LayerIndex == WeightDebugLayerIndex)
		return;

	WeightDebugLayerIndex = LayerIndex;
	SyncLandscapeMaterial();
}

// 지형 전용 PSO를 쓰는 공유 머티리얼을 최초 1회 생성해 반환한다.
UMaterial* ALandscapeActor::GetOrCreateLandscapeMaterial()
{
	if (!LandscapeMaterial)
	{
		LandscapeMaterial = NewObject<UMaterial>(this);
		LandscapeMaterial->PSOType = EPSOType::Landscape;
		LandscapeMaterial->SamplerState = ESamplerState::LinearWrap;
		UpdateLandscapeMaterialTextures(*LandscapeMaterial);
	}
	return LandscapeMaterial;
}

// 현재 지형 머티리얼과 레이어 타일 스케일로 GPU 상수 버퍼 구조체를 채운다.
FLandscapeMaterialConstants ALandscapeActor::BuildMaterialConstants() const
{
	FLandscapeMaterialConstants Constants{};
	Constants.WeightDebugLayerPlusOne = static_cast<uint32>(WeightDebugLayerIndex + 1);
	if (LandscapeMaterial)
	{
		Constants.BaseColor = LandscapeMaterial->BaseColor;
		Constants.SpecularColorShininess = FVector4(
		    LandscapeMaterial->SpecularColor.X,
		    LandscapeMaterial->SpecularColor.Y,
		    LandscapeMaterial->SpecularColor.Z,
		    FMath::Max(1.0f, LandscapeMaterial->Shininess));
		Constants.FlipNormalY = LandscapeMaterial->bFlipNormalY ? 1u : 0u;
	}
	for (int32 LayerIndex = 0; LayerIndex < MaxLayerCount; ++LayerIndex)
	{
		Constants.LayerTileScales[LayerIndex / ChannelsPerWeightmap][LayerIndex % ChannelsPerWeightmap] =
			Layers[LayerIndex].TileScale;
	}
	return Constants;
}

// SplatMap, Albedo, Normal 순으로 공유 머티리얼에 텍스처 참조를 채운다.
void ALandscapeActor::UpdateLandscapeMaterialTextures(UMaterial& Material) const
{
	using FLayout = FLandscapeMaterialConstants;
	Material.Textures.SetNum(FLayout::TextureCount);
	for (int32 MapIndex = 0; MapIndex < WeightmapCount; ++MapIndex)
		Material.Textures[MapIndex] = SplatMaps[MapIndex];
	for (int32 LayerIndex = 0; LayerIndex < MaxLayerCount; ++LayerIndex)
	{
		Material.Textures[FLayout::AlbedoOffset + LayerIndex] = Layers[LayerIndex].AlbedoTexture;
		Material.Textures[FLayout::NormalOffset + LayerIndex] = Layers[LayerIndex].NormalTexture;
	}
}

// 액터의 Splat·레이어 설정을 공유 머티리얼과 모든 청크 프록시에 밀어 넣는다.
void ALandscapeActor::SyncLandscapeMaterial()
{
	if (LandscapeMaterial)
		UpdateLandscapeMaterialTextures(*LandscapeMaterial);
	else
		GetOrCreateLandscapeMaterial();

	// 정점 버퍼를 다시 만들지 않도록 머티리얼 캐시만 갱신한다.
	for (UActorComponent* Component : GetComponents())
	{
		if (ULandscapeComponent* Chunk = Cast<ULandscapeComponent>(Component))
		{
			if (FLandscapeSceneProxy* Proxy = static_cast<FLandscapeSceneProxy*>(Chunk->GetSceneProxy()))
			{
				Proxy->UpdateMaterialState();
			}
		}
	}
}

// Content/Landscape 폴더에 검증용 Splat·레이어 PNG가 있으면 미지정 슬롯에 자동 로드한다.
void ALandscapeActor::LoadDefaultSplatTexturesIfAvailable()
{
	auto TryLoadIfPresent = [](const char* RelativePath) -> UTexture2D*
	{
		std::error_code ErrorCode;
		if (!std::filesystem::exists(FPaths::ProjectContentDir() / RelativePath, ErrorCode))
		{
			return nullptr;
		}
		return UAssetManager::Get().LoadTexture(RelativePath);
	};

	if (!SplatMaps[0])
	{
		SplatMaps[0] = TryLoadIfPresent("Landscape/SplatMap.png");
	}

	struct FDefaultLayerPaths
	{
		const char* Albedo;
		const char* Normal;
	};
	constexpr FDefaultLayerPaths DefaultLayerPaths[] = {
	    {"Landscape/Layer0_Grass.png", "Landscape/Layer0_Grass_Normal.png"},
	    {"Landscape/Layer1_Dirt.png", "Landscape/Layer1_Dirt_Normal.png"},
	    {"Landscape/Layer2_Rock.png", "Landscape/Layer2_Rock_Normal.png"},
	    {"Landscape/Layer3_Sand.png", "Landscape/Layer3_Sand_Normal.png"},
	};
	for (int32 i = 0; i < ChannelsPerWeightmap; ++i)
	{
		if (!Layers[i].AlbedoTexture)
		{
			Layers[i].AlbedoTexture = TryLoadIfPresent(DefaultLayerPaths[i].Albedo);
		}
		if (!Layers[i].NormalTexture)
		{
			Layers[i].NormalTexture = TryLoadIfPresent(DefaultLayerPaths[i].Normal);
		}
	}
}

void ALandscapeActor::Build()
{
	const int32 QuadsX = FMath::Max(1, HeightMapWidth - 1);
	const int32 QuadsY = FMath::Max(1, HeightMapHeight - 1);
	for (int32 BaseY = 0; BaseY < QuadsY; BaseY += QuadsPerChunk)
	{
		for (int32 BaseX = 0; BaseX < QuadsX; BaseX += QuadsPerChunk)
		{
			ULandscapeComponent* Chunk = CreateDefaultSubobject<ULandscapeComponent>(std::format("Chunk_{}_{}", BaseY / QuadsPerChunk, BaseX / QuadsPerChunk));
			Chunk->SetSectionBase(BaseX, BaseY);
			Chunk->SetComponentSizeQuads(QuadsPerChunk);

			// 끝 청크가 작아도 정점 간격을 유지하며 전체 지형을 액터 원점에 맞춘다.
			const float CenterX = BaseX + FMath::Min(QuadsPerChunk, QuadsX - BaseX) * 0.5f;
			const float CenterY = BaseY + FMath::Min(QuadsPerChunk, QuadsY - BaseY) * 0.5f;
			Chunk->SetupAttachment(GetRootComponent(), EAttachmentRule::KeepRelative);
			Chunk->SetRelativeLocation(FVector((QuadsY * 0.5f - CenterY) * SampleSpacing,
			                                  (CenterX - QuadsX * 0.5f) * SampleSpacing, 0.f));
		}
	}
}
