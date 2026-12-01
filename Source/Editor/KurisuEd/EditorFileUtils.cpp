#include "EnginePCH.h"
#include "Editor/KurisuEd/EditorFileUtils.h"

#include "Asset/AssetManager.h"
#include "Core/EngineLog.h"
#include <commdlg.h>
#include <wincodec.h>
#include "Serialization/JsonArchive.h"
#include "Core/Misc/Paths.h"
#include "Editor/Asset/FbxImporter/FbxImporter.h"
#include "Render/ImageLoader.h"

FString FEditorFileUtils::CurrentScenePath = "";

namespace
{
	// 프로젝트 Content/Landscape 안에서 아직 사용하지 않는 PNG 경로를 고른다.
	fs::path GetNewSplatMapPath(const fs::path& FileStem)
	{
		const fs::path ContentDir = FPaths::ProjectContentDir();
		std::error_code Error;
		fs::create_directories(ContentDir / "Landscape", Error);
		if (Error)
			return {};

		fs::path Path = fs::path("Landscape") / FileStem;
		Path += L".png";
		for (int32 Suffix = 1; fs::exists(ContentDir / Path, Error); ++Suffix)
		{
			Path = fs::path("Landscape") / (FileStem.wstring() + L"_" + std::to_wstring(Suffix) + L".png");
		}
		return Error ? fs::path{} : Path;
	}

	// 가중치 네 채널을 알파가 있는 PNG로 저장한다.
	bool WriteSplatMapPng(const fs::path& Path, UINT Width, UINT Height, BYTE* BgraPixels)
	{
		const HRESULT ComResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		if (FAILED(ComResult) && ComResult != RPC_E_CHANGED_MODE)
			return false;

		// COM을 해제하기 전에 인코더와 스트림을 닫는다.
		const bool bSaved = [&]()
		{
			Microsoft::WRL::ComPtr<IWICImagingFactory> Factory;
			Microsoft::WRL::ComPtr<IWICStream> Stream;
			Microsoft::WRL::ComPtr<IWICBitmapEncoder> Encoder;
			Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> Frame;
			WICPixelFormatGUID Format = GUID_WICPixelFormat32bppBGRA;
			const UINT RowPitch = Width * 4;
			return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Factory))) &&
			       SUCCEEDED(Factory->CreateStream(&Stream)) &&
			       SUCCEEDED(Stream->InitializeFromFilename(Path.c_str(), GENERIC_WRITE)) &&
			       SUCCEEDED(Factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &Encoder)) &&
			       SUCCEEDED(Encoder->Initialize(Stream.Get(), WICBitmapEncoderNoCache)) &&
			       SUCCEEDED(Encoder->CreateNewFrame(&Frame, nullptr)) && SUCCEEDED(Frame->Initialize(nullptr)) &&
			       SUCCEEDED(Frame->SetSize(Width, Height)) && SUCCEEDED(Frame->SetPixelFormat(&Format)) &&
			       IsEqualGUID(Format, GUID_WICPixelFormat32bppBGRA) &&
			       SUCCEEDED(Frame->WritePixels(Height, RowPitch, RowPitch * Height, BgraPixels)) &&
			       SUCCEEDED(Frame->Commit()) && SUCCEEDED(Encoder->Commit());
		}();
		if (SUCCEEDED(ComResult))
			CoUninitialize();
		return bSaved;
	}

	// 인코딩이 완료된 뒤에만 최종 이름으로 옮긴다.
	bool SaveSplatMapPng(const fs::path& Destination, UINT Width, UINT Height, BYTE* BgraPixels, bool bReplace)
	{
		wchar_t TempPath[MAX_PATH] = {};
		if (!GetTempFileNameW(Destination.parent_path().c_str(), L"smp", 0, TempPath))
			return false;

		const bool bSaved = WriteSplatMapPng(TempPath, Width, Height, BgraPixels) &&
		                    MoveFileExW(TempPath, Destination.c_str(), bReplace ? MOVEFILE_REPLACE_EXISTING : 0);
		if (!bSaved)
			DeleteFileW(TempPath);
		return bSaved;
	}

	// 저장한 PNG를 로드하고, 에셋을 만들지 못했으면 새 파일을 정리한다.
	UTexture2D* LoadSavedSplatMap(const fs::path& RelativePath, bool bSaved)
	{
		if (bSaved)
		{
			if (UTexture2D* Texture = UAssetManager::Get().LoadTexture(FPaths::ToUtf8(RelativePath)))
				return Texture;
		}
		if (!RelativePath.empty())
		{
			std::error_code Error;
			fs::remove(FPaths::ProjectContentDir() / RelativePath, Error);
		}
		MessageBoxW(GetActiveWindow(), L"Could not add the Splat Map PNG to the project.", L"Splat Map", MB_OK | MB_ICONERROR);
		return nullptr;
	}
}

// PNG 파일을 선택하고, 취소하면 빈 경로를 반환한다.
std::filesystem::path FEditorFileUtils::OpenPngFileDialog(const wchar_t* Title)
{
	wchar_t FilePath[32768] = {};
	OPENFILENAMEW Dialog = {};
	Dialog.lStructSize = sizeof(Dialog);
	Dialog.hwndOwner = GetActiveWindow();
	Dialog.lpstrFile = FilePath;
	Dialog.nMaxFile = static_cast<DWORD>(std::size(FilePath));
	Dialog.lpstrFilter = L"PNG Files (*.png)\0*.png\0";
	Dialog.lpstrTitle = Title;
	Dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	return GetOpenFileNameW(&Dialog) ? fs::path(FilePath) : fs::path{};
}

// 외부 PNG를 Content에 복사하고 SplatMap 텍스처 에셋으로 불러온다.
UTexture2D* FEditorFileUtils::ImportSplatMap()
{
	const fs::path Source = OpenPngFileDialog(L"Import Splat Map");
	if (Source.empty())
		return nullptr;
	if (_wcsicmp(Source.extension().c_str(), L".png") != 0)
		return LoadSavedSplatMap({}, false);

	const fs::path RelativePath = GetNewSplatMapPath(Source.stem());
	std::error_code Error;
	const bool bCopied = !RelativePath.empty() &&
	    fs::copy_file(Source, FPaths::ProjectContentDir() / RelativePath, fs::copy_options::none, Error);
	return LoadSavedSplatMap(bCopied ? RelativePath : fs::path{}, bCopied);
}

// 기본 SplatMap PNG를 만들고 프로젝트 텍스처 에셋으로 불러온다.
UTexture2D* FEditorFileUtils::CreateDefaultSplatMap()
{
	const fs::path RelativePath = GetNewSplatMapPath(L"DefaultSplatMap");
	if (RelativePath.empty())
		return LoadSavedSplatMap({}, false);

	const fs::path Destination = FPaths::ProjectContentDir() / RelativePath;
	BYTE Pixel[] = {0, 0, 255, 0};
	const bool bSaved = SaveSplatMapPng(Destination, 1, 1, Pixel, false);
	return LoadSavedSplatMap(bSaved ? RelativePath : fs::path{}, bSaved);
}

// 사용자가 고른 곳에 현재 SplatMap의 RGBA 가중치를 PNG로 내보낸다.
void FEditorFileUtils::ExportSplatMap(FImageData Image, int32 MapIndex)
{
	HWND Owner = GetActiveWindow();
	if (!Image.IsValid() || Image.Format != DXGI_FORMAT_R8G8B8A8_UNORM ||
	    static_cast<uint64>(Image.Width) * Image.Height * 4 != static_cast<uint64>(Image.Pixels.Num()))
	{
		MessageBoxW(Owner, L"Could not read the Splat Map pixels.", L"Export Splat Map", MB_OK | MB_ICONERROR);
		return;
	}

	wchar_t FilePath[32768] = {};
	const std::wstring SuggestedName = L"SplatMap_" + std::to_wstring(MapIndex + 1) + L".png";
	wcscpy_s(FilePath, std::size(FilePath), SuggestedName.c_str());
	OPENFILENAMEW Dialog = {};
	Dialog.lStructSize = sizeof(Dialog);
	Dialog.hwndOwner = Owner;
	Dialog.lpstrFile = FilePath;
	Dialog.nMaxFile = static_cast<DWORD>(std::size(FilePath));
	Dialog.lpstrFilter = L"PNG Files (*.png)\0*.png\0";
	Dialog.lpstrDefExt = L"png";
	Dialog.lpstrTitle = L"Export Splat Map";
	Dialog.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
	if (!GetSaveFileNameW(&Dialog))
		return;

	const fs::path Destination = FilePath;
	// WIC의 BGRA 순서로 바꾸면서 네 번째 레이어의 알파 값을 보존한다.
	for (int32 Offset = 0; Offset < Image.Pixels.Num(); Offset += 4)
		std::swap(Image.Pixels[Offset], Image.Pixels[Offset + 2]);
	if (_wcsicmp(Destination.extension().c_str(), L".png") != 0 ||
	    !SaveSplatMapPng(Destination, Image.Width, Image.Height, Image.Pixels.GetData(), true))
		MessageBoxW(Owner, L"Could not save the Splat Map PNG.", L"Export Splat Map", MB_OK | MB_ICONERROR);
}

void FEditorFileUtils::ImportFbx(EFbxImportMode Mode)
{
	wchar_t FilePath[32768] = {};
	OPENFILENAMEW Dialog = {};
	Dialog.lStructSize = sizeof(Dialog);
	Dialog.hwndOwner = GetActiveWindow();
	Dialog.lpstrFile = FilePath;
	Dialog.nMaxFile = static_cast<DWORD>(std::size(FilePath));
	Dialog.lpstrFilter = L"FBX Files (*.fbx)\0*.fbx\0";
	Dialog.lpstrTitle = Mode == EFbxImportMode::Static ? L"Import Static Mesh" : L"Import Skeletal Mesh";
	Dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	if (!GetOpenFileNameW(&Dialog))
	{
		const DWORD Error = CommDlgExtendedError();
		if (Error != 0)
			KRS_LOG(Error, "FBX file dialog failed: {}", Error);
		return;
	}

	// 파일 선택의 UTF-16 경로를 Importer가 받는 UTF-8로 변환한다.
	const auto Utf8 = std::filesystem::path(FilePath).generic_u8string();
	FFbxImportResult Result;
	FString Error;
	if (!FFbxImporter::ImportToAssets(FString(Utf8.begin(), Utf8.end()), Mode, Result, Error))
	{
		KRS_LOG(Error, "FBX Import failed: {}", Error);
		MessageBoxW(Dialog.hwndOwner, L"Failed to import FBX. Check the Output Log for errors.", L"FBX Import", MB_OK | MB_ICONERROR);
	}
	// 성공·skip·경고는 Importer가 기록하므로 여기서 다시 출력하지 않는다.
}

bool FEditorFileUtils::NewScene(UWorld* World)
{
	if (!World)
		return false;

	World->ClearWorld();

	CurrentScenePath.clear();

	return true;
}

bool FEditorFileUtils::SaveScene(UWorld* World)
{
	if (!World)
		return false;

	if (CurrentScenePath.empty())
	{
		return SaveSceneAs(World);
	}

	if (!FJsonArchive::SaveWorld(World, CurrentScenePath))
	{
		KRS_LOG(Error, "Failed to save scene: {}", CurrentScenePath);

		MessageBoxW(
		    GetActiveWindow(),
		    L"Failed to save the scene.\nCheck the path and write permission.",
		    L"Save Failed",
		    MB_OK | MB_ICONERROR);
		return false;
	}
	KRS_LOG(Info, "Save Scene : {}", CurrentScenePath);

	return true;
}

bool FEditorFileUtils::SaveSceneAs(UWorld* World)
{
	if (!World)
		return false;

	FString FilePath = OpenSaveSceneDialog();

	if (FilePath.empty())
		return false;

	FilePath = std::filesystem::absolute(FilePath).lexically_normal().string();

	if (!FJsonArchive::SaveWorld(World, FilePath))
	{
		KRS_LOG(Error, "Failed to save scene: {}", FilePath);

		MessageBoxW(
		    GetActiveWindow(),
		    L"Failed to save the scene.\nCheck the path and write permission.",
		    L"Save Failed",
		    MB_OK | MB_ICONERROR);

		return false;
	}

	CurrentScenePath = FilePath;

	KRS_LOG(Info, "Save Scene As : {}", CurrentScenePath);

	return true;
}

bool FEditorFileUtils::LoadScene(UWorld* World)
{
	if (!World)
		return false;

	const FString FilePath = OpenLoadSceneDialog();

	// 파일 선택 취소
	if (FilePath.empty())
		return false;

	return LoadScene(World, FilePath);
}

bool FEditorFileUtils::LoadScene(UWorld* World, const FString& InFilePath)
{
	if (!World || InFilePath.empty())
		return false;

	const FString FilePath = std::filesystem::absolute(InFilePath).lexically_normal().string();

	if (!FJsonArchive::LoadWorld(World, FilePath))
		return false;

	// 이제 이 파일이 현재 Scene
	CurrentScenePath = FilePath;

	KRS_LOG(Info, "Load Scene : {}", CurrentScenePath);

	return true;
}

FString FEditorFileUtils::OpenSaveSceneDialog()
{
	char FilePath[MAX_PATH] = {};

	OPENFILENAMEA ofn = {};
	ofn.lStructSize = sizeof(OPENFILENAMEA);
	ofn.hwndOwner = nullptr;
	ofn.lpstrFile = FilePath;
	ofn.nMaxFile = MAX_PATH;

	ofn.lpstrFilter = "Scene Files (*.scene)\0*.scene\0";
	ofn.lpstrDefExt = "scene";
	const FString SceneDirectory = FPaths::ToUtf8(FPaths::ProjectScenesDir());
	ofn.lpstrInitialDir = SceneDirectory.c_str();

	ofn.Flags =
	    OFN_PATHMUSTEXIST |
	    OFN_OVERWRITEPROMPT |
	    OFN_NOCHANGEDIR;

	if (GetSaveFileNameA(&ofn))
	{
		return FString(FilePath);
	}

	return FString();
}

FString FEditorFileUtils::OpenLoadSceneDialog()
{
	char FilePath[MAX_PATH] = {};

	OPENFILENAMEA ofn = {};
	ofn.lStructSize = sizeof(OPENFILENAMEA);
	ofn.hwndOwner = nullptr;

	ofn.lpstrFile = FilePath;
	ofn.nMaxFile = MAX_PATH;

	ofn.lpstrFilter =
	    "Scene Files (*.scene)\0*.scene\0"
	    "All Files (*.*)\0*.*\0";

	ofn.lpstrDefExt = "scene";
	ofn.lpstrInitialDir = "Scene/";

	ofn.Flags =
	    OFN_FILEMUSTEXIST |
	    OFN_PATHMUSTEXIST |
	    OFN_NOCHANGEDIR;

	if (GetOpenFileNameA(&ofn))
	{
		return FString(FilePath);
	}

	return FString();
}
