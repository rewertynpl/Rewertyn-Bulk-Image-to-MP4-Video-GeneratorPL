
//Copyright (c) 2025 Marcin Matysek (RewertynPL) under MIT License

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h> // Do stylów kontrolek
#include <iostream>
#include <vector>
#include <string>
#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <cwctype>
#include <thread>
#include <atomic>

// Linkowanie biblioteki kontrolek systemowych (często potrzebne w MinGW, w MSVC zwykle automatyczne)
#pragma comment(lib, "comctl32.lib")

namespace fs = std::filesystem;

// Identyfikatory kontrolek GUI
#define ID_EDIT_MAX_FRAMES 101
#define ID_COMBO_QUALITY   102
#define ID_BTN_START       103
#define ID_EDIT_LOG        104
#define ID_STATIC_FRAMES   105
#define ID_STATIC_QUALITY  106

// Zmienne globalne uchwytów
HWND hMainWnd;
HWND hEditFrames, hComboQuality, hBtnStart, hLog;
std::atomic<bool> isRunning(false);

// Struktura ustawień
struct Settings {
    int maxFrames;
    int crf; // Constant Rate Factor dla FFmpeg (jakość)
    std::wstring preset; // Preset kompresji
};

// Funkcja dodająca tekst do loga w oknie
void AppendLog(const std::wstring& text) {
    if (!hLog) return;
    
    // Ponieważ ta funkcja może być wywołana z innego wątku, używamy PostMessage lub SendMessage w bezpieczny sposób
    // Tutaj dla uproszczenia zakładamy, że SendMessage z tekstem jest obsługiwane, 
    // ale lepiej zbudować bufor. W prostym GUI WinAPI SendMessage jest blokujące, ale działa.
    
    int len = GetWindowTextLength(hLog);
    SendMessage(hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    std::wstring msg = text + L"\r\n";
    SendMessage(hLog, EM_REPLACESEL, 0, (LPARAM)msg.c_str());
}

// Wrapper na polecenia systemowe (z ukrywaniem okna konsoli)
bool executeCommand(const std::wstring& command) {
    AppendLog(L"> CMD: " + command);
    
    // Używamy _wsystem. W GUI okno konsoli może mignąć. 
    // Aby to zrobić profesjonalnie bez mignięcia, należałoby użyć CreateProcess, 
    // ale dla zachowania zwięzłości kodu zostajemy przy _wsystem.
    int result = _wsystem(command.c_str());
    
    if (result != 0) {
        AppendLog(L"ERROR: Command failed with code " + std::to_wstring(result));
        return false;
    }
    return true;
}

// Główna logika przetwarzania (uruchamiana w wątku)
void ProcessingThread(Settings settings) {
    isRunning = true;
    EnableWindow(hBtnStart, FALSE); // Blokada przycisku
    AppendLog(L"--- STARTING PROCESS ---");
    AppendLog(L"Max Frames: " + std::to_wstring(settings.maxFrames));
    AppendLog(L"Quality CRF: " + std::to_wstring(settings.crf));
    AppendLog(L"Image Duration: 1.2 seconds");

    fs::path scriptPath = fs::current_path();
    fs::path outputRootName = L"output_MP4";
    fs::path tempFramesFolderName = L"_temp_frames";

    fs::path baseSourcePath = scriptPath;
    fs::path outputRootPath = scriptPath / outputRootName;
    fs::path tempFramesPath = scriptPath / tempFramesFolderName;

    if (!fs::exists(outputRootPath)) {
        AppendLog(L"Creating output dir: " + outputRootPath.wstring());
        fs::create_directories(outputRootPath);
    }

    // Sprawdzenie narzędzi
    if (_wsystem(L"magick -version >nul 2>&1") != 0) {
        AppendLog(L"CRITICAL ERROR: ImageMagick (magick) not found in PATH!");
        isRunning = false; EnableWindow(hBtnStart, TRUE); return;
    }
    if (_wsystem(L"ffmpeg -version >nul 2>&1") != 0) {
        AppendLog(L"CRITICAL ERROR: FFmpeg not found in PATH!");
        isRunning = false; EnableWindow(hBtnStart, TRUE); return;
    }

    for (const auto& dirEntry : fs::recursive_directory_iterator(baseSourcePath)) {
        if (dirEntry.is_directory()) {
            fs::path currentSourceDir = dirEntry.path();

            // Pomijanie folderów systemowych skryptu
            if (currentSourceDir == tempFramesPath || currentSourceDir == outputRootPath) continue;
            
            // Sprawdzenie czy nie jest podkatalogiem output/temp
            std::wstring srcStr = currentSourceDir.wstring();
            if (srcStr.find(tempFramesPath.wstring()) == 0 || srcStr.find(outputRootPath.wstring()) == 0) continue;

            AppendLog(L"Processing dir: " + currentSourceDir.filename().wstring());

            fs::path relativePath = fs::relative(currentSourceDir, baseSourcePath);
            fs::path targetOutputDirForThisMP4 = outputRootPath / relativePath;

            if (!fs::exists(targetOutputDirForThisMP4)) {
                fs::create_directories(targetOutputDirForThisMP4);
            }

            // Czyszczenie temp
            if (fs::exists(tempFramesPath)) fs::remove_all(tempFramesPath);
            fs::create_directory(tempFramesPath);

            // Zbieranie JPG
            std::vector<fs::path> jpgFiles;
            for (const auto& fileEntry : fs::directory_iterator(currentSourceDir)) {
                if (fileEntry.is_regular_file()) {
                    std::wstring ext = fileEntry.path().extension().wstring();
                    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c){ return std::towlower(c); });
                    if (ext == L".jpg" || ext == L".jpeg") {
                        jpgFiles.push_back(fileEntry.path());
                    }
                }
            }
            std::sort(jpgFiles.begin(), jpgFiles.end());

            if (jpgFiles.empty()) {
                AppendLog(L"No JPGs found. Skipping.");
                continue;
            }

            // Przygotowanie klatek (ImageMagick)
            int count = 0;
            for (const auto& jpgFile : jpgFiles) {
                if (count >= settings.maxFrames) break;
                count++;
                
                std::wstring tempFrameName = L"frame_" + std::to_wstring(count) + L".jpg";
                fs::path tempFrameFile = tempFramesPath / tempFrameName;

                // Użycie "-quality 100" dla najwyższej jakości obrazka tymczasowego
                std::wstring cmd = L"magick \"" + jpgFile.wstring() + L"\" -quality 100 \"" + tempFrameFile.wstring() + L"\"";
                if (!executeCommand(cmd)) count--;
            }

            if (count > 0) {
                // Generowanie MP4 (FFmpeg)
                std::wstring baseName = currentSourceDir.filename().stem().wstring();
                if (baseName.empty()) baseName = L"video";
                fs::path outFile = targetOutputDirForThisMP4 / (baseName + L".mp4");

                std::wostringstream ss;
                // Framerate 5/6 = 0.8333 fps => 1 klatka trwa 1.2 sekundy (1 / 0.8333 = 1.2)
                // -c:v libx264: kodek wideo
                // -r 30: wyjściowy framerate (powiela klatki, żeby wideo było płynne w odtwarzaczach)
                // -pix_fmt yuv420p: dla kompatybilności
                // -crf: jakość (im mniej tym lepiej)
                // -preset: szybkość kompresji (wolniej = mniejszy plik przy tej samej jakości)
                ss << L"ffmpeg -y -framerate 5/6 -i \"" << (tempFramesPath / L"frame_%d.jpg").wstring() 
                   << L"\" -c:v libx264 -r 30 -pix_fmt yuv420p -crf " << settings.crf 
                   << L" -preset " << settings.preset << L" \"" << outFile.wstring() << L"\"";
                
                if (executeCommand(ss.str())) {
                    AppendLog(L"SUCCESS: Created " + outFile.filename().wstring());
                } else {
                    AppendLog(L"FAILURE: FFmpeg error.");
                }
            }
        }
    }

    // Sprzątanie końcowe
    if (fs::exists(tempFramesPath)) fs::remove_all(tempFramesPath);

    AppendLog(L"--- DONE ---");
    EnableWindow(hBtnStart, TRUE);
    isRunning = false;
    MessageBox(hMainWnd, L"Przetwarzanie zakończone!", L"Info", MB_OK | MB_ICONINFORMATION);
}

// Obsługa zdarzeń okna
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_CREATE:
        {
            // Etykieta Max Frames
            CreateWindow(L"STATIC", L"Maks. obrazków:", WS_VISIBLE | WS_CHILD, 20, 20, 120, 20, hwnd, (HMENU)ID_STATIC_FRAMES, NULL, NULL);
            // Input Max Frames
            hEditFrames = CreateWindow(L"EDIT", L"10", WS_VISIBLE | WS_CHILD | WS_BORDER | ES_NUMBER, 150, 20, 50, 20, hwnd, (HMENU)ID_EDIT_MAX_FRAMES, NULL, NULL);

            // Etykieta Jakość
            CreateWindow(L"STATIC", L"Jakość Wideo:", WS_VISIBLE | WS_CHILD, 20, 50, 120, 20, hwnd, (HMENU)ID_STATIC_QUALITY, NULL, NULL);
            // Combo Box Jakość
            hComboQuality = CreateWindow(L"COMBOBOX", NULL, WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST, 150, 50, 150, 200, hwnd, (HMENU)ID_COMBO_QUALITY, NULL, NULL);
            SendMessage(hComboQuality, CB_ADDSTRING, 0, (LPARAM)L"Ultra Wysoka (Bezstratna)");
            SendMessage(hComboQuality, CB_ADDSTRING, 0, (LPARAM)L"Wysoka (Zalecana)");
            SendMessage(hComboQuality, CB_ADDSTRING, 0, (LPARAM)L"Średnia");
            SendMessage(hComboQuality, CB_ADDSTRING, 0, (LPARAM)L"Niska (Mały plik)");
            SendMessage(hComboQuality, CB_SETCURSEL, 1, 0); // Domyślnie Wysoka

            // Przycisk Start
            hBtnStart = CreateWindow(L"BUTTON", L"START", WS_VISIBLE | WS_CHILD | BS_DEFPUSHBUTTON, 320, 20, 100, 50, hwnd, (HMENU)ID_BTN_START, NULL, NULL);

            // Log Area
            hLog = CreateWindow(L"EDIT", NULL, WS_VISIBLE | WS_CHILD | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 20, 90, 400, 250, hwnd, (HMENU)ID_EDIT_LOG, NULL, NULL);

            // Ustawienie czcionki GUI (domyślna systemowa jest brzydka)
            HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            EnumChildWindows(hwnd, [](HWND hChild, LPARAM lParam) -> BOOL {
                SendMessage(hChild, WM_SETFONT, (WPARAM)lParam, TRUE);
                return TRUE;
            }, (LPARAM)hFont);
        }
        break;

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_BTN_START) {
            if (isRunning) return 0;

            // Pobierz ustawienia z GUI
            wchar_t buffer[10];
            GetWindowText(hEditFrames, buffer, 10);
            int frames = _wtoi(buffer);
            if (frames <= 0) frames = 10; // Fallback

            int qualityIdx = SendMessage(hComboQuality, CB_GETCURSEL, 0, 0);
            
            Settings s;
            s.maxFrames = frames;
            
            // Mapowanie wyboru na ustawienia FFmpeg
            switch (qualityIdx) {
                case 0: s.crf = 0;  s.preset = L"veryslow"; break; // Ultra (Lossless)
                case 1: s.crf = 18; s.preset = L"slow"; break;     // High
                case 2: s.crf = 23; s.preset = L"medium"; break;   // Medium
                case 3: s.crf = 28; s.preset = L"fast"; break;     // Low
                default: s.crf = 23; s.preset = L"medium"; break;
            }

            // Uruchomienie wątku
            std::thread(ProcessingThread, s).detach();
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    const wchar_t CLASS_NAME[] = L"ImageToMp4Class";

    WNDCLASS wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    RegisterClass(&wc);

    hMainWnd = CreateWindowEx(
        0, CLASS_NAME, L"Generator MP4 (1.2s/img)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 460, 400,
        NULL, NULL, hInstance, NULL
    );

    if (hMainWnd == NULL) return 0;

    ShowWindow(hMainWnd, nCmdShow);

    MSG msg = {};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}