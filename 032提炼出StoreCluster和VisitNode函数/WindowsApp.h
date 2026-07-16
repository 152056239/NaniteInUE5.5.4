#pragma once
#include <windows.h>
extern "C" void OnKeyDown(unsigned long long inKeyCode);
namespace Alice {
    template<typename T>
    class WindowsApp {
    public:
        HWND hWnd;
        WindowsApp(HINSTANCE hInstance, int inCanvasWidth, int inCanvasHeight) {
            WNDCLASSEX wndClassEx;
            wndClassEx.cbSize = sizeof(WNDCLASSEX);
            wndClassEx.style = CS_HREDRAW | CS_VREDRAW;
            wndClassEx.cbClsExtra = NULL;//class
            wndClassEx.cbWndExtra = NULL;//instance
            wndClassEx.hInstance = hInstance;
            wndClassEx.hIcon = LoadIcon(NULL, IDI_APPLICATION);
            wndClassEx.hIconSm = LoadIcon(NULL, IDI_APPLICATION);
            wndClassEx.hCursor = LoadCursor(NULL, IDC_ARROW);
            wndClassEx.hbrBackground = NULL;
            wndClassEx.lpszMenuName = NULL;
            wndClassEx.lpszClassName = L"BattleFire";
            wndClassEx.lpfnWndProc = WindowProc;
            if (!RegisterClassEx(&wndClassEx)) {
                MessageBox(NULL, L"Register Class Failed!", L"Error", MB_OK | MB_ICONERROR);
                return;
            }
            RECT rect;
            rect.left = 0;
            rect.top = 0;
            rect.right = inCanvasWidth;
            rect.bottom = inCanvasHeight;
            AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
            int windowWidth = rect.right - rect.left;
            int windowHeight = rect.bottom - rect.top;
            hWnd = CreateWindowEx(
                0,
                L"BattleFire",
                L"Alice Window",
                WS_OVERLAPPEDWINDOW,
                CW_USEDEFAULT, CW_USEDEFAULT, windowWidth, windowHeight,
                NULL, NULL, hInstance, NULL
            );
            if (!hWnd) {
                MessageBox(NULL, L"Create Window Failed!", L"Error", MB_OK | MB_ICONERROR);
                return;
            }
            ((T*)this)->Init(inCanvasWidth, inCanvasHeight);
            ShowWindow(hWnd, SW_SHOW);
            UpdateWindow(hWnd);
        }
        static LRESULT CALLBACK WindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            switch (uMsg) {
            case WM_DESTROY:
                PostQuitMessage(0);
                break;
            case WM_KEYDOWN:
                OnKeyDown(wParam);
                break;
            }
            return DefWindowProc(hWnd, uMsg, wParam, lParam);
        }
    };
}