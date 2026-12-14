// ToothTray.cpp : Defines the entry point for the application.
//

#include "framework.h"
#include "ToothTray.h"
#include <memory>
#include <winrt/base.h>

#include "debuglog.h"
#include "BluetoothAudioDevices.h"
#include "TrayIcon.h"
#include "ToothTrayMenu.h"

#include <string>
#include <vector>
#include <algorithm>
#include <cwctype>
#include <shellapi.h>   // CommandLineToArgvW

// CommandLineToArgvW lives in Shell32.
#pragma comment(lib, "Shell32.lib")

#define MAX_LOADSTRING 100

// Global Variables:
HINSTANCE hInst;                                // current instance
WCHAR szTitle[MAX_LOADSTRING];                  // The title bar text
WCHAR szWindowClass[MAX_LOADSTRING];            // the main window class name
constexpr UINT WM_TRAYICON = WM_APP;

BluetoothAudioDeviceEnumerator bluetoothAudioDeviceEmumerator;
ToothTrayMenu trayMenu;
TrayIcon trayIcon;

// Forward declarations of functions included in this code module:
ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    About(HWND, UINT, WPARAM, LPARAM);

// ---------------------------------------------------------------------------
// Command line support
// ---------------------------------------------------------------------------

enum class CliMode {
    Tray,         // no recognized switch -> run as tray app
    Connect,
    Disconnect,
    Help
};

struct CliArgs {
    CliMode mode = CliMode::Tray;
    std::wstring deviceName;
};

// Case-insensitive substring test.
static bool CaseInsensitiveContains(std::wstring_view haystack, std::wstring_view needle) {
    if (needle.empty() || haystack.empty())
        return false;

    auto toLower = [](wchar_t c) -> wchar_t {
        return static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c)));
    };

    return std::search(haystack.begin(), haystack.end(),
                       needle.begin(), needle.end(),
                       [&](wchar_t a, wchar_t b) { return toLower(a) == toLower(b); })
           != haystack.end();
}

// Parse the process command line. Supports:
//   ToothTray.exe --connect "Device Name"
//   ToothTray.exe --disconnect "Device Name"
//   short forms: -c / -d  and forward slash: /connect /disconnect
//   --help / -h / /?  -> show usage
static CliArgs ParseCommandLine() {
    CliArgs result;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg = argv[i];
            bool isConnect    = (arg == L"--connect"    || arg == L"-c" || arg == L"/connect");
            bool isDisconnect = (arg == L"--disconnect" || arg == L"-d" || arg == L"/disconnect");
            bool isHelp       = (arg == L"--help"       || arg == L"-h" || arg == L"/?");

            if (isHelp) {
                result.mode = CliMode::Help;
                break;
            }

            if ((isConnect || isDisconnect) && i + 1 < argc) {
                result.mode = isConnect ? CliMode::Connect : CliMode::Disconnect;
                result.deviceName = argv[++i];
            }
        }
        LocalFree(argv);
    }

    return result;
}

static const wchar_t* UsageText() {
    return
        L"ToothTray - Bluetooth audio switch\n\n"
        L"Usage:\n"
        L"  ToothTray.exe                 Start the tray application\n"
        L"  ToothTray.exe --connect \"Device Name\"     Connect a device\n"
        L"  ToothTray.exe --disconnect \"Device Name\"  Disconnect a device\n\n"
        L"Short forms: -c / -d  (also /connect /disconnect)\n"
        L"Device name matching is case-insensitive and uses substring matching,\n"
        L"e.g. --connect \"Ausdom\" matches \"Ausdom M05\".\n\n"
        L"Exit codes: 0 = ok, 2 = device not found, 3 = error.";
}

// Find a connector by (case-insensitive substring) device name.
// Returns index into the vector, or -1 if not found.
static int FindConnectorByName(std::vector<BluetoothConnector>& connectors,
                               const std::wstring& name) {
    for (size_t i = 0; i < connectors.size(); ++i) {
        if (CaseInsensitiveContains(connectors[i].DeviceName(), name))
            return static_cast<int>(i);
    }
    return -1;
}

// Run the command-line (headless) path: connect or disconnect a device and exit.
static int RunCliMode(const CliArgs& args) {
    if (args.mode == CliMode::Help) {
        MessageBoxW(nullptr, UsageText(), L"ToothTray", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    winrt::init_apartment();

    std::vector<BluetoothConnector> connectors =
        bluetoothAudioDeviceEmumerator.EnumerateAudioDevices();

    int idx = FindConnectorByName(connectors, args.deviceName);
    if (idx < 0) {
        DebugLogl(DebugLogStream{} << L"Device not found: " << args.deviceName.c_str());
        return 2;
    }

    try {
        if (args.mode == CliMode::Connect) {
            connectors[idx].Connect();
            DebugLogl(DebugLogStream{} << L"Connected: " << connectors[idx].DeviceName().data());
        } else {
            connectors[idx].Disconnect();
            DebugLogl(DebugLogStream{} << L"Disconnected: " << connectors[idx].DeviceName().data());
        }
    } catch (...) {
        return 3;
    }

    return 0;
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                     _In_opt_ HINSTANCE hPrevInstance,
                     _In_ LPWSTR    lpCmdLine,
                     _In_ int       nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    // Command-line switches take precedence and run headless (no tray UI).
    CliArgs cli = ParseCommandLine();
    if (cli.mode == CliMode::Connect || cli.mode == CliMode::Disconnect) {
        return RunCliMode(cli);
    }
    if (cli.mode == CliMode::Help) {
        MessageBoxW(nullptr, UsageText(), L"ToothTray", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    // TODO: Place code here.
    winrt::init_apartment();

    // Initialize global strings
    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_TOOTHTRAY, szWindowClass, MAX_LOADSTRING);
    MyRegisterClass(hInstance);

    // Perform application initialization:
    if (!InitInstance (hInstance, nCmdShow))
    {
        return FALSE;
    }

    MSG msg;

    // Main message loop:
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return (int) msg.wParam;
}

//
//  FUNCTION: MyRegisterClass()
//
//  PURPOSE: Registers the window class.
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style          = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc    = WndProc;
    wcex.cbClsExtra     = 0;
    wcex.cbWndExtra     = 0;
    wcex.hInstance      = hInstance;
    wcex.hIcon          = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_TOOTHTRAY));
    wcex.hCursor        = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground  = (HBRUSH)(COLOR_WINDOW+1);
    wcex.lpszMenuName   = MAKEINTRESOURCEW(IDC_TOOTHTRAY);
    wcex.lpszClassName  = szWindowClass;
    wcex.hIconSm        = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

//
//   FUNCTION: InitInstance(HINSTANCE, int)
//
//   PURPOSE: Saves instance handle and creates main window
//
//   COMMENTS:
//
//        In this function, we save the instance handle in a global variable and
//        create and display the main program window.
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
   hInst = hInstance; // Store instance handle in our global variable

   HWND hWnd = CreateWindowW(szWindowClass, szTitle, WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr, nullptr, hInstance, nullptr);

   if (!hWnd)
   {
      return FALSE;
   }

   //bluetoothRadio = BluetoothRadio::FindFirst();
   //bluetoothRadio.RegisterDeviceChange(hWnd);
   //watcher = std::make_unique<BluetoothDeviceWatcher>();
   //watcher->Start();

   HICON hIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCE(IDI_TOOTHTRAY), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
   trayIcon.Initialize(hWnd, hIcon, 0, WM_TRAYICON, NULL);

   //ShowWindow(hWnd, nCmdShow);
   UpdateWindow(hWnd);

   return TRUE;
}


//
//  FUNCTION: WndProc(HWND, UINT, WPARAM, LPARAM)
//
//  PURPOSE: Processes messages for the main window.
//
//  WM_COMMAND  - process the application menu
//  WM_PAINT    - Paint the main window
//  WM_DESTROY  - post a quit message and return
//
//
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_COMMAND:
        {
            int commandId = LOWORD(wParam);
            // Parse the menu selections:
            switch (commandId)
            {
            case IDM_EXIT:
                DestroyWindow(hWnd);
                break;
            default:
                if (trayMenu.TryHandleCommand(commandId))
                    break;

                return DefWindowProc(hWnd, message, wParam, lParam);
            }
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    //case WM_DEVICECHANGE:
    //    BluetoothRadio::HandleDeviceChangeMessage(wParam, lParam);
    //    break;
    default:
        WORD event;
        if (trayIcon.HandleMessage(message, lParam, &event)) {
            if (event == WM_CONTEXTMENU || event == NIN_SELECT || event == NIN_KEYSELECT) {
                std::vector<BluetoothConnector> connectors = bluetoothAudioDeviceEmumerator.EnumerateAudioDevices();
                trayMenu.BuildMenu(connectors);
                trayMenu.ShowPopupMenu(hWnd, wParam);
            }
            break;
        }

        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}
