#include <windows.h>

// ウィンドウに対する命令（クリックされた等）を処理する関数
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_LBUTTONDOWN: // 左クリックでウィンドウを掴んで動かせるようにする
            PostMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        case WM_RBUTTONDOWN: // 右クリックで終了
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd) {
    // 1. ウィンドウの設定（クラス登録）
    const char CLASS_NAME[] = "MascotWindowClass";
    WNDCLASS wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); // 背景を黒にする
    RegisterClass(&wc);

    // 2. ウィンドウの作成（透過設定を有効にする WS_EX_LAYERED）
    HWND hwnd = CreateWindowEx(
        WS_EX_LAYERED | WS_EX_TOPMOST, // 透過属性 ＋ 常に最前面
        CLASS_NAME, "Mascot", WS_POPUP, // 枠なしウィンドウ
        100, 100, 300, 300,            // 表示位置とサイズ
        NULL, NULL, hInstance, NULL
    );

    // 3. 透明色の指定（黒色 RGB(0,0,0) を透明にする）
    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), 0, LWA_COLORKEY);

    ShowWindow(hwnd, nShowCmd);

    // 4. メッセージループ（プログラムを動かし続ける）
    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}