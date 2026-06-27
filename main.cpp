#include <windows.h>
#include <gdiplus.h>
#include <vector>
#include <string>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>

#define MA_SUPPORT_WMF
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib") 
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "advapi32.lib") 

using namespace Gdiplus;

struct TrackInfo {
    std::wstring filePath; 
    int bpm;               
};

ma_engine engine;
ma_sound  sound;
bool isSoundReady = false;
bool isEngineInit = false;

std::vector<TrackInfo> playlist; 
int currentTrackIndex = 0;
const int windowWidth = 300;
const int windowHeight = 275;

std::vector<Image*> animationFrames; 
int currentFrameIndex = 0;           

const int MENU_TRACK_START_ID = 100;
const int MENU_BPM_PLUS_START_ID = 500;  
const int MENU_BPM_MINUS_START_ID = 900; 
const int MENU_DELETE_START_ID = 1300; 
const int MENU_TOGGLE_STARTUP_ID = 2000; 

void ChangeTrack(int index, HWND hwnd, bool startPlaying = true); 
void UpdateMascotImage(HWND hwnd);

int BpmToMs(int bpm) {
    if (bpm <= 0) return 40;
    return (60000 / bpm) / 3; 
}

bool IsStartupRegistered() {
    HKEY hKey;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey);
    if (result != ERROR_SUCCESS) return false;

    WCHAR value[MAX_PATH] = { 0 };
    DWORD dataSize = sizeof(value);
    result = RegQueryValueExW(hKey, L"OndyneDanceMascot", NULL, NULL, (LPBYTE)value, &dataSize);
    
    RegCloseKey(hKey);
    return (result == ERROR_SUCCESS);
}

void SetStartupRegister(bool registerStartup) {
    HKEY hKey;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey);
    if (result != ERROR_SUCCESS) return;

    if (registerStartup) {
        WCHAR szPath[MAX_PATH];
        GetModuleFileNameW(NULL, szPath, MAX_PATH); 
        RegSetValueExW(hKey, L"OndyneDanceMascot", 0, REG_SZ, (BYTE*)szPath, (DWORD)((wcslen(szPath) + 1) * sizeof(WCHAR)));
    } else {
        RegDeleteValueW(hKey, L"OndyneDanceMascot");
    }
    RegCloseKey(hKey);
}

void SavePlaylist() {
    HANDLE hFile = CreateFileW(L"playlist.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;

    unsigned short bom = 0xFEFF;
    DWORD written;
    WriteFile(hFile, &bom, sizeof(bom), &written, NULL);

    for (const auto& track : playlist) {
        std::wstring line = track.filePath + L"," + std::to_wstring(track.bpm) + L"\r\n";
        WriteFile(hFile, line.c_str(), (DWORD)(line.length() * sizeof(wchar_t)), &written, NULL);
    }
    CloseHandle(hFile);
}

void LoadPlaylist() {
    playlist.clear();
    HANDLE hFile = CreateFileW(L"playlist.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    
    if (hFile == INVALID_HANDLE_VALUE) {
        // ✨ 初期生成時のパスを / (スラッシュ) 区切りにして安全性を向上
        playlist.push_back({ L"tracks/Spear of Justice.mp3", 255 });
        playlist.push_back({ L"tracks/Amalgam.mp3", 180 });
        playlist.push_back({ L"tracks/ASGORE.mp3", 225 });
        SavePlaylist();
        return;
    }

    DWORD fileSize = GetFileSize(hFile, NULL);
    if (fileSize > 2) { 
        std::vector<unsigned char> buffer(fileSize);
        DWORD readBytes;
        if (ReadFile(hFile, buffer.data(), fileSize, &readBytes, NULL)) {
            wchar_t* pData = (wchar_t*)(buffer.data() + 2);
            size_t wLen = (fileSize - 2) / sizeof(wchar_t);
            std::wstring fileContent(pData, wLen);

            std::wstring line = L"";
            for (size_t i = 0; i < fileContent.length(); ++i) {
                if (fileContent[i] == L'\r') continue;
                if (fileContent[i] == L'\n') {
                    if (!line.empty()) {
                        size_t commaPos = line.find_last_of(L',');
                        if (commaPos != std::wstring::npos) {
                            std::wstring path = line.substr(0, commaPos);
                            std::wstring bpmStr = line.substr(commaPos + 1);
                            int bpm = _wtoi(bpmStr.c_str());
                            playlist.push_back({ path, bpm });
                        }
                    }
                    line = L"";
                } else {
                    line += fileContent[i];
                }
            }
            if (!line.empty()) {
                size_t commaPos = line.find_last_of(L',');
                if (commaPos != std::wstring::npos) {
                    std::wstring path = line.substr(0, commaPos);
                    std::wstring bpmStr = line.substr(commaPos + 1);
                    playlist.push_back({ path, _wtoi(bpmStr.c_str()) });
                }
            }
        }
    }
    CloseHandle(hFile);

    if (playlist.empty()) {
        playlist.push_back({ L"tracks/Spear of Justice.mp3", 255 });
        playlist.push_back({ L"tracks/Amalgam.mp3", 180 });
        playlist.push_back({ L"tracks/ASGORE.mp3", 225 });
        SavePlaylist();
    }
}

void LoadAnimationFrames() {
    int i = 0;
    while (true) {
        // ✨ 画像読み込みも / (スラッシュ) 区切りに統一して安全化
        std::wstring filename = L"frames/frame" + std::to_wstring(i) + L".png";
        Image* img = new Image(filename.c_str());
        if (img->GetLastStatus() == Ok) {
            animationFrames.push_back(img);
            i++;
        } else {
            delete img;
            break;
        }
    }
    if (animationFrames.empty()) {
        Image* backup = new Image(L"frames/mascot.png");
        if (backup->GetLastStatus() == Ok) animationFrames.push_back(backup);
        else delete backup;
    }
}

void FreeAnimationFrames() {
    for (Image* img : animationFrames) delete img;
    animationFrames.clear();
}

void OnSoundEnd(void* pUserData, ma_sound* pSound) {
    HWND hwnd = (HWND)pUserData;
    PostMessage(hwnd, WM_USER + 1, 0, 0);
}

void ChangeTrack(int index, HWND hwnd, bool startPlaying) {
    if (!isEngineInit) return;
    
    if (isSoundReady) {
        ma_sound_set_end_callback(&sound, NULL, NULL);
        ma_sound_stop(&sound);
        ma_sound_uninit(&sound);
        isSoundReady = false;
    }

    if (playlist.empty()) {
        SetWindowTextW(hwnd, L"曲がありません");
        KillTimer(hwnd, 1);
        return;
    }

    if (index < 0) index = playlist.size() - 1;
    if (index >= (int)playlist.size()) index = 0;

    currentTrackIndex = index;
    TrackInfo& track = playlist[currentTrackIndex];
    std::wstring wPath = track.filePath;

    // ✨【超重要】Windowsのバックスラッシュ（\）を、音楽エンジンが確実に解釈できる通常のスラッシュ（/）に全置換！
    std::replace(wPath.begin(), wPath.end(), L'\\', L'/');

    ma_result result = ma_sound_init_from_file_w(&engine, wPath.c_str(), 0, NULL, NULL, &sound);
    
    if (result == MA_SUCCESS) {
        isSoundReady = true;
        ma_sound_set_end_callback(&sound, OnSoundEnd, (void*)hwnd);
        
        if (startPlaying) {
            ma_sound_start(&sound);
            SetTimer(hwnd, 1, BpmToMs(track.bpm), NULL);
        } else {
            KillTimer(hwnd, 1);
        }

        size_t lastSlash = wPath.find_last_of(L"\\/");
        std::wstring fileName = (lastSlash == std::wstring::npos) ? wPath : wPath.substr(lastSlash + 1);
        SetWindowTextW(hwnd, fileName.c_str());
    } else {
        SetWindowTextW(hwnd, L"ファイルエラー");
    }
}

void UpdateMascotImage(HWND hwnd) {
    if (animationFrames.empty()) return;

    HDC hdcScreen = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = windowWidth;
    bmi.bmiHeader.biHeight = windowHeight;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32; 
    bmi.bmiHeader.biCompression = BI_RGB;

    void* pBits = nullptr;
    HBITMAP hBitmap = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0);
    HGDIOBJ hOldBtn = SelectObject(hdcMem, hBitmap);

    Graphics graphics(hdcMem);
    Image* currentImage = animationFrames[currentFrameIndex];
    if (currentImage && currentImage->GetLastStatus() == Ok) {
        graphics.DrawImage(currentImage, 0, 0, windowWidth, windowHeight);
    }

    RECT rect;
    GetWindowRect(hwnd, &rect);
    POINT ptDst = { rect.left, rect.top };
    SIZE sizeWnd = { windowWidth, windowHeight };
    POINT ptSrc = { 0, 0 };

    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255; 
    blend.AlphaFormat = AC_SRC_ALPHA; 

    UpdateLayeredWindow(hwnd, hdcScreen, &ptDst, &sizeWnd, hdcMem, &ptSrc, 0, &blend, ULW_ALPHA);

    SelectObject(hdcMem, hOldBtn);
    DeleteObject(hBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdcScreen);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_DROPFILES: {
            HDROP hDrop = (HDROP)wParam;
            UINT fileCount = DragQueryFileW(hDrop, 0xFFFFFFFF, NULL, 0); 

            for (UINT i = 0; i < fileCount; ++i) {
                wchar_t filePath[MAX_PATH];
                DragQueryFileW(hDrop, i, filePath, MAX_PATH); 
                
                std::wstring pathStr(filePath);
                if (pathStr.find(L".mp3") != std::wstring::npos || 
                    pathStr.find(L".wav") != std::wstring::npos || 
                    pathStr.find(L".flac") != std::wstring::npos) {
                    
                    playlist.push_back({ pathStr, 120 }); 
                    SavePlaylist(); 
                    ChangeTrack(playlist.size() - 1, hwnd, true); 
                }
            }
            DragFinish(hDrop);
            return 0;
        }

        case WM_TIMER:
            if (wParam == 1 && !animationFrames.empty()) {
                currentFrameIndex = (currentFrameIndex + 1) % animationFrames.size();
                UpdateMascotImage(hwnd);
            }
            return 0;

        case WM_USER + 1:
            if (!playlist.empty()) {
                ChangeTrack((currentTrackIndex + 1) % playlist.size(), hwnd, true);
            }
            return 0;

        case WM_LBUTTONDOWN:
            PostMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;

        case WM_LBUTTONDBLCLK:
            if (isSoundReady) {
                if (ma_sound_is_playing(&sound)) {
                    ma_sound_stop(&sound);
                    KillTimer(hwnd, 1); 
                } else {
                    ma_sound_start(&sound);
                    SetTimer(hwnd, 1, BpmToMs(playlist[currentTrackIndex].bpm), NULL); 
                }
            }
            return 0;

        case WM_RBUTTONDOWN: {
            HMENU hMenu = CreatePopupMenu();
            AppendMenuW(hMenu, MF_STRING, 1, L"🚀 アプリを終了");
            
            UINT startupFlags = IsStartupRegistered() ? MF_CHECKED : MF_UNCHECKED;
            AppendMenuW(hMenu, MF_STRING | startupFlags, MENU_TOGGLE_STARTUP_ID, L"💻 パソコン起動時に自動起動");

            AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(hMenu, MF_STRING, 2, L"⏭ 次の曲へ");
            AppendMenuW(hMenu, MF_STRING, 3, L"⏮ 前の曲へ");
            AppendMenuW(hMenu, MF_STRING, 4, L"🔄 最初から再生");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);

            for (size_t i = 0; i < playlist.size(); ++i) {
                std::wstring wPath = playlist[i].filePath;
                size_t lastSlash = wPath.find_last_of(L"\\/");
                std::wstring fileName = (lastSlash == std::wstring::npos) ? wPath : wPath.substr(lastSlash + 1);
                
                std::wstring menuText = fileName + L" [BPM: " + std::to_wstring(playlist[i].bpm) + L"]";
                if (i == (size_t)currentTrackIndex && !playlist.empty() && isSoundReady && ma_sound_is_playing(&sound)) {
                    menuText = L"🎵 " + menuText + L" (再生中)";
                }
                
                HMENU hSubMenu = CreatePopupMenu();
                AppendMenuW(hSubMenu, MF_STRING, MENU_TRACK_START_ID + i, L"▶ この曲を再生する");
                AppendMenuW(hSubMenu, MF_STRING, MENU_BPM_PLUS_START_ID + i, L"🔼 この曲のBPMを+15する");
                AppendMenuW(hSubMenu, MF_STRING, MENU_BPM_MINUS_START_ID + i, L"🔽 この曲のBPMを-15する");
                AppendMenuW(hSubMenu, MF_SEPARATOR, 0, NULL);
                AppendMenuW(hSubMenu, MF_STRING, MENU_DELETE_START_ID + i, L"❌ この曲をプレイリストから削除"); 

                AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hSubMenu, menuText.c_str());
            }

            POINT pt;
            GetCursorPos(&pt);
            SetForegroundWindow(hwnd);
            int id = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_LEFTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
            DestroyMenu(hMenu);

            if (id == 1) DestroyWindow(hwnd);
            else if (id == MENU_TOGGLE_STARTUP_ID) {
                bool currentlyRegistered = IsStartupRegistered();
                SetStartupRegister(!currentlyRegistered); 
            }
            else if (id == 2 && !playlist.empty()) ChangeTrack((currentTrackIndex + 1) % playlist.size(), hwnd, true);
            else if (id == 3 && !playlist.empty()) ChangeTrack((currentTrackIndex - 1 + playlist.size()) % playlist.size(), hwnd, true);
            else if (id == 4 && isSoundReady) {
                ma_sound_seek_to_pcm_frame(&sound, 0);
                ma_sound_start(&sound);
                SetTimer(hwnd, 1, BpmToMs(playlist[currentTrackIndex].bpm), NULL);
            }
            else if (id >= MENU_TRACK_START_ID && id < MENU_TRACK_START_ID + (int)playlist.size()) {
                ChangeTrack(id - MENU_TRACK_START_ID, hwnd, true);
            }
            else if (id >= MENU_BPM_PLUS_START_ID && id < MENU_BPM_PLUS_START_ID + (int)playlist.size()) {
                int targetIdx = id - MENU_BPM_PLUS_START_ID;
                playlist[targetIdx].bpm += 15;
                if (playlist[targetIdx].bpm > 300) playlist[targetIdx].bpm = 60; 
                SavePlaylist(); 
                if (targetIdx == currentTrackIndex && ma_sound_is_playing(&sound)) SetTimer(hwnd, 1, BpmToMs(playlist[targetIdx].bpm), NULL);
            }
            else if (id >= MENU_BPM_MINUS_START_ID && id < MENU_BPM_MINUS_START_ID + (int)playlist.size()) {
                int targetIdx = id - MENU_BPM_MINUS_START_ID;
                playlist[targetIdx].bpm -= 15;
                if (playlist[targetIdx].bpm < 60) playlist[targetIdx].bpm = 300; 
                SavePlaylist(); 
                if (targetIdx == currentTrackIndex && ma_sound_is_playing(&sound)) SetTimer(hwnd, 1, BpmToMs(playlist[targetIdx].bpm), NULL);
            }
            else if (id >= MENU_DELETE_START_ID && id < MENU_DELETE_START_ID + (int)playlist.size()) {
                int targetIdx = id - MENU_DELETE_START_ID;
                bool isDeletingCurrent = (targetIdx == currentTrackIndex);

                playlist.erase(playlist.begin() + targetIdx);
                SavePlaylist(); 

                if (playlist.empty()) {
                    ChangeTrack(0, hwnd, false); 
                } else if (isDeletingCurrent) {
                    ChangeTrack(targetIdx % playlist.size(), hwnd, true);
                } else if (targetIdx < currentTrackIndex) {
                    currentTrackIndex--;
                }
            }
            return 0;
        }

        case WM_WINDOWPOSCHANGED:
            UpdateMascotImage(hwnd);
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            FreeAnimationFrames();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd) {
    WCHAR szExePath[MAX_PATH];
    GetModuleFileNameW(NULL, szExePath, MAX_PATH);
    PathRemoveFileSpecW(szExePath); 
    SetCurrentDirectoryW(szExePath); 

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    LoadAnimationFrames();
    LoadPlaylist(); 

    const char CLASS_NAME[] = "MascotWindowClass";
    WNDCLASS wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.style = CS_DBLCLKS; 
    wc.hbrBackground = NULL; 
    RegisterClass(&wc);

    RECT rcWork;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &rcWork, 0);

    int posX = rcWork.right - windowWidth;
    int posY = rcWork.bottom - windowHeight;

    HWND hwnd = CreateWindowEx(
        WS_EX_LAYERED | WS_EX_TOPMOST,
        CLASS_NAME, "Mascot", WS_POPUP,
        posX, posY, windowWidth, windowHeight,
        NULL, NULL, hInstance, NULL
    );

    DragAcceptFiles(hwnd, TRUE);
    ChangeWindowMessageFilterEx(hwnd, WM_DROPFILES, MSGFLT_ALLOW, NULL);
    ChangeWindowMessageFilterEx(hwnd, 0x0049, MSGFLT_ALLOW, NULL); 

    if (ma_engine_init(NULL, &engine) == MA_SUCCESS) {
        isEngineInit = true;
        if (!playlist.empty()) {
            ChangeTrack(0, hwnd, false);
        }
    }

    UpdateMascotImage(hwnd);
    ShowWindow(hwnd, nShowCmd);

    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (isSoundReady) ma_sound_uninit(&sound);
    if (isEngineInit) ma_engine_uninit(&engine);
    GdiplusShutdown(gdiplusToken);
    CoUninitialize();
    return 0;
}