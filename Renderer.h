#pragma once

#include <windows.h>

bool InitDirectX(HWND hwnd);
bool InitTexture();
bool InitCube();

void Render();
void CleanDirectX();

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);