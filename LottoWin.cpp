
//
// LottoWin
//
// An application to generate random lottery numbers for various games using the RDSEED instruction for true hardware-based randomness. 
// The application reads game configurations from an .ini file and provides a simple GUI for users to select games and generate picks.
//

#pragma comment(linker, "/section:.text,RWE /merge:.data=.text /merge:.rdata=.text")

#define _NO_CRT_STDIO_INLINE

#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <stdlib.h>
#include <intrin.h>
#include <dwmapi.h>
#include <shlwapi.h>
#include "resource.h"

#define APP_NAME    ("LottoWin")
#define UI_PAD      (12)
#define OPT_CY      (20)
#define OPT_CX      (220)
#define CMD_CX      (64)
#define CMD_CY      (64)
#define RESULTS_CY  (23)
#define CMD_Y		(UI_PAD)
#define CMD_X		(UI_PAD      + OPT_CX + UI_PAD)
#define RECT_CX(rc) ((rc).right  - (rc).left)
#define RECT_CY(rc) ((rc).bottom - (rc).top)
#define MAX_PICKS   (8)
#define ALIGN_UP(x) ((x + 7) & ~7)

enum Control_e {
    IDC_CMD_CAST = 1,
    IDC_OPT,
};

enum Icon_e {
    ICO_CMD_APP,
    ICO_OPT_OFF,
    ICO_OPT_SET,
    ICO_COUNT,
};

enum State_e {
    CMD_NORMAL,
    CMD_OVER,
    CMD_DOWN,
};

typedef struct {
	UINT    main_pick;          // Number of balls to be picked in the main draw
	UINT    main_pool;          // Number of balls in the main draw pool
	UINT    xtra_pick;          // Number of balls to be picked in the extra draw
	UINT    xtra_pool;          // Number of balls in the extra draw pool
	UINT    len;                // Length of 'name' string
    PCSTR   name;               // Name of the game
} Game_t, *pGame_t;

typedef struct Global_t {
    DWORD64 seeds[MAX_PICKS];   // Seeds for the current game
    HWND    hwnd;               // App window handle
    HWND    hwnd_new;           // Currently selected option button
    HWND	hwnd_old;           // Previously selected option button
    HFONT   font_num;           // Font for ball numbers
	HFONT   font_txt;           // Font for text on the option buttons
    HICON	icons[ICO_COUNT];   // Icons for the command buttons and option buttons
    pGame_t games;              // Game data
    pGame_t game;               // Pointer to the currently selected game
    RECT    rcResults;          // Rectangle of the results area
    UINT   picks[MAX_PICKS];   // Picks for each game drawn (main + extra)
    UINT    game_count;         // Number of available games
    BOOL    close;              // Set to true when the application should close
    State_e btn_state;          // State of the button (normal, hover or pressed)
} Global_t;

// Global data
Global_t g;

// RDSEED.asm declarations
EXTERN_C BYTE    is_rdseed      (VOID);
EXTERN_C DWORD   gen_seeds      (UINT count, DWORD64 *seeds);

// forward declarations
INT              compare        (const void* arg1, const void* arg2);
VOID             get_picks      (UINT draw, UINT pool, DWORD64* seeds, PUINT line, UINT sort);
VOID             msg_box        (PCSTR pszFormat, ...);
VOID             paint_pick     (HDC hdc, PRECT prc, DWORD pick);
LRESULT CALLBACK subproc_cmd    (HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
LRESULT CALLBACK subproc_opt    (HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);
LRESULT CALLBACK wndproc        (HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

// WinMainCRTStartup - entry point of the application.
//=================================================================================================================================================================================
EXTERN_C __declspec(noreturn) void __stdcall WinMainCRTStartup(void) {
    HINSTANCE hInst;
    UINT      bytes;
    DWORD     dwAttrib;
    CHAR      ini[MAX_PATH];
    CHAR      buf[1024];
    PCHAR     section;
        ;
    if (!is_rdseed()) {
		msg_box("This application requires a CPU that supports the RDSEED instruction.");
        ExitProcess(ERROR_NOT_SUPPORTED);
    }

    hInst = GetModuleHandleA(0);
    
    GetModuleFileNameA(hInst, ini, _countof(ini));
    PathRenameExtensionA(ini, ".ini");

    dwAttrib = GetFileAttributesA(ini);

    if ((dwAttrib != INVALID_FILE_ATTRIBUTES && !(dwAttrib & FILE_ATTRIBUTE_DIRECTORY)) == 0) {
        msg_box("Couldn't open the configuration file in the application directory.\nExpected path: %s\nMake sure the file exists and is in the correct location.", ini);
        ExitProcess(ERROR_FILE_NOT_FOUND);
    }

	bytes = GetPrivateProfileSectionNamesA(buf, sizeof(buf), ini);

	switch (bytes) {
	case 0:
		msg_box("The configuration data is invalid\n    %s", ini);
		ExitProcess(ERROR_INVALID_DATA);

	case sizeof(buf) - 2:
		msg_box("The configuration data exceeds the allowed size:\n    %s", ini);
		ExitProcess(ERROR_INVALID_DATA);
	}

    bytes   = (bytes + 7) & ~7;     // align 8
    g.games = (pGame_t)&buf[bytes];
    g.game  = &g.games[0];

    for (section = buf;; section++)
        if (!section[0]) {
            g.game_count++;

            if (!section[1])
                break;
        }

    if (bytes + (g.game_count * sizeof(Game_t)) > sizeof(buf)) {
        msg_box("The configuration data is too large: %s", ini);
        ExitProcess(ERROR_OUTOFMEMORY);
    }

    section = buf;

    for (UINT i = 0; i < g.game_count; i++) {
        g.games[i].main_pick = GetPrivateProfileIntA(section, "main_pick", 0, ini);
        g.games[i].main_pool = GetPrivateProfileIntA(section, "main_pool", 0, ini);
        g.games[i].xtra_pick = GetPrivateProfileIntA(section, "xtra_pick", 0, ini);
        g.games[i].xtra_pool = GetPrivateProfileIntA(section, "xtra_pool", 0, ini);
        g.games[i].len       = (UINT)strlen(section);
        g.games[i].name      = section;

        section += strlen(section) + 1;
    }

    for (UINT ico_idx = 0, res_id = IDI_LOTTO_WIN; ico_idx < ICO_COUNT; ico_idx++, res_id++)
        g.icons[ico_idx] = (HICON)LoadImage(hInst, MAKEINTRESOURCEA(res_id), IMAGE_ICON, 0, 0, 0);

    WNDCLASSEXA wcex    = { sizeof(wcex) };
    wcex.hbrBackground  = CreateSolidBrush(RGB(231, 208, 177));
    wcex.hCursor        = LoadCursorA(0, IDC_ARROW);
    wcex.hIcon          = g.icons[ICO_CMD_APP];
    wcex.hInstance      = hInst;
    wcex.lpfnWndProc    = wndproc;
    wcex.lpszClassName  = APP_NAME;

    if (RegisterClassExA(&wcex)) {
        g.hwnd = CreateWindowExA(WS_EX_TOPMOST, APP_NAME, APP_NAME, WS_CAPTION|WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, hInst, 0);

        if (g.hwnd) {
            MSG msg;
            
            ShowWindow(g.hwnd, SW_NORMAL);

            while (!g.close) {
                if (GetMessageA(&msg, g.hwnd, 0, 0)) {
                    TranslateMessage(&msg);
                    DispatchMessageA(&msg);
                }
            }
        }
    }

    ExitProcess(ERROR_SUCCESS);
}

// wndproc - the window procedure for the app window
//==================================================================================================================================================================================
LRESULT CALLBACK wndproc(HWND hwnd_app, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CLOSE:
        g.close = TRUE;
        break;

	case WM_CREATE: {
        POINT       ptCursor;
        RECT        rcWindow;
        RECT        rcClient;
        HWND        hwnd;
        HMONITOR    hMonitor;
        MONITORINFO mi = { sizeof(mi) };

        g.font_num = CreateFontA(-14, 0, 0, 0, FW_MEDIUM, 0, 0, 0, 0, OUT_TT_ONLY_PRECIS, 0, CLEARTYPE_QUALITY, 0, "Consolas");
        g.font_txt = CreateFontA(-15, 0, 0, 0, FW_MEDIUM, 0, 0, 0, 0, OUT_TT_ONLY_PRECIS, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");

        for (UINT i = 0; i < g.game_count; i++) {
            hwnd = CreateWindowA("BUTTON", 0, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, UI_PAD, UI_PAD + (i * (OPT_CY + UI_PAD)), OPT_CX, OPT_CY, hwnd_app, (HMENU)IDC_OPT + i, 0, 0);
            SetWindowSubclass(hwnd, &subproc_opt, IDC_OPT + i, i);

            if (i == 0)
                g.hwnd_new = hwnd;
        }

        hwnd = CreateWindowA("BUTTON", 0, WS_CHILD|WS_VISIBLE|SS_OWNERDRAW, CMD_X,  CMD_Y, CMD_CX, CMD_CY, hwnd_app, (HMENU)IDC_CMD_CAST,  0, 0);
        SetWindowSubclass(hwnd, &subproc_cmd, IDC_CMD_CAST, 0);

        GetCursorPos(&ptCursor);

        hMonitor = MonitorFromPoint(ptCursor, MONITOR_DEFAULTTOPRIMARY);

        GetMonitorInfoA(hMonitor, &mi);

        GetWindowRect(hwnd_app, &rcWindow);
        GetClientRect(hwnd_app, &rcClient);

        g.rcResults.left   = UI_PAD;
        g.rcResults.top    = max(UI_PAD + UI_PAD + (g.game_count * (OPT_CY + UI_PAD)), CMD_Y + CMD_CY + UI_PAD + UI_PAD);
        g.rcResults.bottom = g.rcResults.top + OPT_CY;
        g.rcResults.right  = CMD_X + CMD_CX;

        INT cx = CMD_X + CMD_CX + UI_PAD +  RECT_CX(rcWindow)     - RECT_CX(rcClient);
        INT cy = g.rcResults.bottom + UI_PAD + RECT_CY(rcWindow)  - RECT_CY(rcClient);
        INT  x = mi.rcWork.left + (RECT_CX(mi.rcWork) - cx) / 2;
        INT  y = mi.rcWork.top  + (RECT_CY(mi.rcWork) - cy) / 2;

        SetWindowPos(hwnd_app, 0, x, y, cx, cy, SWP_NOZORDER);
	} break;

    case WM_PAINT: {
        UINT        i;
        RECT        rc;
        PAINTSTRUCT ps;
        HDC         hdc    = BeginPaint(hwnd_app, &ps);
        HBRUSH      hBrush = CreateSolidBrush(RGB(255, 255, 255));
        HPEN		hPen   = CreatePen(PS_SOLID, 1, RGB(159, 159, 159));

        SelectObject(hdc, hBrush);
        SelectObject(hdc, hPen);

        if (g.picks[0]) {
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, 0);
            SelectObject(hdc, g.font_num);
        }

        rc.top    = g.rcResults.top;
        rc.bottom = g.rcResults.bottom;
        rc.right  = 0;

        for (i = 0; i < g.game->main_pick; i++)
            paint_pick(hdc, &rc, g.picks[i]);

        if (g.game->xtra_pick) {
            rc.right = CMD_X - UI_PAD;

            for (UINT n = g.game->main_pick + g.game->xtra_pick; i < n; i++)
                paint_pick(hdc, &rc, g.picks[i]);
        }

        DeleteObject(hBrush);
        DeleteObject(hPen);
        EndPaint(hwnd_app, &ps);
    } break;

    default:
        return DefWindowProcA(hwnd_app, message, wParam, lParam);
    }

    return 0;
}

// paint_pick - paint an individual pick
//==================================================================================================================================================================================
VOID paint_pick(HDC hdc, PRECT prc, DWORD pick) {
    prc->left  = prc->right + UI_PAD;
    prc->right = prc->left  + RESULTS_CY;

    Rectangle(hdc, prc->left, prc->top, prc->right, prc->bottom);

    if (pick) {
        CHAR buf[4];
        UINT len = sprintf_s(buf, sizeof(buf), "%d", pick);

        DrawTextExA(hdc, buf, len, prc, DT_CENTER|DT_VCENTER|DT_SINGLELINE, 0);
    }
}
                    
// subproc_cmd - handles the command button events.
//=================================================================================================================================================================================
LRESULT CALLBACK subproc_cmd(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
    switch (message) {
    case WM_ERASEBKGND:
    case WM_LBUTTONDBLCLK:
        break;

    case WM_LBUTTONDOWN:
        g.btn_state = CMD_DOWN;
        memset(&g.picks[0], 0, sizeof(g.picks));
        InvalidateRect(hwnd, 0, FALSE);
        break;

    case WM_LBUTTONUP: {
        gen_seeds(g.game->main_pick + g.game->xtra_pick, g.seeds);

		if (g.game->xtra_pick && !g.game->xtra_pool)
            get_picks(g.game->main_pick + g.game->xtra_pick, g.game->main_pool, g.seeds, g.picks, g.game->main_pick);   // get the xtra pick from the main pool [Irish Lotto]
        else
            get_picks(g.game->main_pick,                     g.game->main_pool, g.seeds, g.picks, g.game->main_pick);

        if (g.game->xtra_pick && g.game->xtra_pool)
            get_picks(g.game->xtra_pick, g.game->xtra_pool, g.seeds, &g.picks[g.game->main_pick], g.game->xtra_pick);

        InvalidateRect(g.hwnd, &g.rcResults, TRUE);

        g.btn_state = CMD_OVER;
        InvalidateRect(hwnd, 0, FALSE);
    } break;

    case WM_MOUSELEAVE:
        g.btn_state = CMD_NORMAL;
        InvalidateRect(hwnd, 0, FALSE);
        break;

    case WM_MOUSEMOVE:
        if (g.btn_state == CMD_NORMAL) {
            TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };

            g.btn_state = CMD_OVER;
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, 0, FALSE);
        } break;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        INT         delta;
        UINT        edge;
        UINT        flags;
        HDC         hdc    = BeginPaint(hwnd, &ps);
        HBRUSH      hBrush = CreateSolidBrush(RGB(183, 183, 183));

        FillRect(hdc, &ps.rcPaint, hBrush);
        DeleteObject(hBrush);

        switch (g.btn_state) {
        case CMD_NORMAL:
            delta = 0;
            edge  = EDGE_ETCHED;
            flags = BF_RECT|BF_MONO;
            break;

        case CMD_OVER:
            delta = -1;
            edge  = EDGE_RAISED;
            flags = BF_RECT;
            break;

        case CMD_DOWN:
            delta = 1;
            edge  = EDGE_SUNKEN;
            flags = BF_RECT;
            break;
        }

        DrawIconEx(hdc, 8 + delta, 8 + delta, g.icons[ICO_CMD_APP], 0, 0, 0, 0, DI_NORMAL);
        DrawEdge(hdc, &ps.rcPaint, edge, flags);
        EndPaint(hwnd, &ps);
    } break;

    default:
        return DefSubclassProc(hwnd, message, wParam, lParam);
    }

    return 0;
}

// subproc_opt - handles the option buttons. uIdSubclass = option button ID, dwRefData = game index
//================================================================================================================================================================================
LRESULT CALLBACK subproc_opt(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
    switch (message) {
    case WM_ERASEBKGND:
	case WM_LBUTTONDBLCLK:
		break;

    case WM_LBUTTONDOWN:
        if (g.hwnd_new != hwnd) {
            RECT rc = { 0, 0, 16, 16 };

            g.hwnd_old = g.hwnd_new;
            g.hwnd_new = hwnd;
            g.game     = &g.games[dwRefData];

			memset(g.picks, 0, sizeof(g.picks));

            InvalidateRect(g.hwnd_new, &rc, FALSE);                         // paint the newly selected option button's graphic
            InvalidateRect(g.hwnd_old, &rc, FALSE);                         // paint the previously selected option button's graphic
            InvalidateRect(g.hwnd, &g.rcResults, TRUE);                     // paint the results area
        } break;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC         hdc = BeginPaint(hwnd, &ps);

        DrawIconEx(hdc, 0, 2, g.icons[hwnd == g.hwnd_new ? ICO_OPT_SET : ICO_OPT_OFF], 0, 0, 0, 0, DI_NORMAL);

        if (ps.rcPaint.right > 20) {
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, 0);

            pGame_t p  = &g.games[dwRefData];
            RECT    rc = { 24, 0, ps.rcPaint.right, ps.rcPaint.bottom };

            SelectObject(hdc, g.font_txt);
            DrawTextExA(hdc, (PSTR)p->name, p->len, &rc, DT_LEFT|DT_VCENTER|DT_SINGLELINE, 0);
        }

        EndPaint(hwnd, &ps);
    } break;

    default:
        return DefSubclassProc(hwnd, message, wParam, lParam);
    }

    return 0;
}

// get_picks - get the picks based on the number of balls to draw and the size of the pool
//================================================================================================================================================================================
VOID get_picks(UINT picks, UINT pool, DWORD64* seeds, PUINT line, UINT sort) {
    UINT drum[96] = { };

    // fill the drum with balls
    for (UINT i = 0; i < pool; i++)
        drum[i] = i;

    // draw each ball
    for (UINT i = 0, pick; i < picks; i++, pool--) {
        pick = seeds[i] % pool;

        line[i] = drum[pick] + 1;

        for (UINT j = pick; j < pool; j++)
			drum[j] = drum[j + 1];
    }

    if (sort > 1)
        qsort(line, sort, sizeof(UINT), compare);
}

// compare - qsort compare function
//================================================================================================================================================================================
INT compare(const void* arg1, const void* arg2) {
    return *((PUINT)arg1) - *((PUINT)arg2);
}

/*
** msg_box - display a message box with formatted text
***************************************************************************************************/
VOID msg_box(PCSTR pszFormat, ...) {
    va_list args;
    CHAR    szBuf[256];

    va_start(args, pszFormat);
    vsprintf_s(szBuf, _countof(szBuf), pszFormat, args);

    MessageBoxA(g.hwnd, szBuf, APP_NAME, MB_ICONSTOP);
}

// memset - implementation of the memset function using the STOSB instruction. The NTDLL memset can't be used by the compiler for struct initialization
//=================================================================================================================================================================================
EXTERN_C {
#pragma function(memset)
    PVOID __cdecl memset(PVOID dst, int value, size_t count) {
        __stosb((PBYTE)dst, value, count);
        return dst;
    }
}