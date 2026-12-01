#pragma once

#include <Windows.h>

class FSplashScreen
{
public:
	static void Show(HINSTANCE hInstance, const FString& ImagePath, bool bShowProgress = true);
	static bool IsShown();
	static void SetText(const FString& Text);
	static void SetText(const std::wstring& Text);

	static void SetProgress(float Ratio);
	static void Hide();
};