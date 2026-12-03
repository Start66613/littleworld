/* SPDX-License-Identifier: MIT */
#include "host_display.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

static HWND s_window;
static HDC s_window_dc;
static HBITMAP s_bitmap;
static HDC s_bitmap_dc;
static void *s_bitmap_bits;
static int s_running = 1;

/* ------------------------------------------------------------- rendering */

void lw_host_window_present(const lv_area_t *area, const uint16_t *src)
{
    if (s_bitmap_bits == NULL) {
        return;
    }
    uint8_t *dst = (uint8_t *)s_bitmap_bits;
    for (int y = area->y1; y <= area->y2; y++) {
        uint8_t *row = dst + (size_t)y * LW_HOST_WIDTH * 4;
        const uint16_t *pixels = src + (size_t)y * LW_HOST_WIDTH + area->x1;
        for (int x = area->x1; x <= area->x2; x++) {
            uint16_t pixel = *pixels++;
            row[x * 4 + 0] = (uint8_t)((pixel & 0x1F) * 255 / 31);          /* B */
            row[x * 4 + 1] = (uint8_t)(((pixel >> 5) & 0x3F) * 255 / 63);   /* G */
            row[x * 4 + 2] = (uint8_t)(((pixel >> 11) & 0x1F) * 255 / 31);  /* R */
            row[x * 4 + 3] = 0;
        }
    }
    if (s_window != NULL) {
        RECT rect = {area->x1, area->y1, area->x2 + 1, area->y2 + 1};
        InvalidateRect(s_window, &rect, FALSE);
    }
}

/* ----------------------------------------------------------------- window */

static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    lw_host_pointer_t *pointer = lw_host_pointer();
    switch (message) {
    case WM_CLOSE:
        s_running = 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (s_bitmap_dc != NULL) {
            BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
                   ps.rcPaint.bottom - ps.rcPaint.top, s_bitmap_dc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE:
        pointer->x = (int)(short)LOWORD(lparam);
        pointer->y = (int)(short)HIWORD(lparam);
        return 0;
    case WM_LBUTTONDOWN: {
        SetCapture(hwnd);
        pointer->x = (int)(short)LOWORD(lparam);
        pointer->y = (int)(short)HIWORD(lparam);
        pointer->pressed = 1;
        return 0;
    }
    case WM_LBUTTONUP:
        pointer->x = (int)(short)LOWORD(lparam);
        pointer->y = (int)(short)HIWORD(lparam);
        pointer->pressed = 0;
        ReleaseCapture();
        return 0;
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE) {
            s_running = 0;
            PostMessage(hwnd, WM_CLOSE, 0, 0);
        }
        return 0;
    default:
        return DefWindowProc(hwnd, message, wparam, lparam);
    }
}

/* LVGL's own thread. Nothing else touches LVGL after lw_host_display_init()
 * and the page build are done on the main thread, so a single worker keeps the
 * renderer single-threaded while the message pump stays responsive. */
static DWORD WINAPI ui_thread(LPVOID arg)
{
    (void)arg;
    while (s_running) {
        lv_timer_handler();
        Sleep(4);
    }
    return 0;
}

int lw_host_run_window(void)
{
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    wc.lpszClassName = "LittleWorldHost";
    RegisterClassA(&wc);

    RECT rect = {0, 0, LW_HOST_WIDTH, LW_HOST_HEIGHT};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);
    s_window = CreateWindowExA(0, "LittleWorldHost", "Little World  |  ESP32-P4 desktop simulator",
                               WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                               rect.right - rect.left, rect.bottom - rect.top, NULL, NULL, wc.hInstance, NULL);
    if (s_window == NULL) {
        printf("cannot create the window\n");
        return 1;
    }

    s_window_dc = GetDC(s_window);
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = LW_HOST_WIDTH;
    bmi.bmiHeader.biHeight = -LW_HOST_HEIGHT; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    s_bitmap = CreateDIBSection(s_window_dc, &bmi, DIB_RGB_COLORS, &s_bitmap_bits, NULL, 0);
    if (s_bitmap == NULL) {
        printf("cannot create the DIB\n");
        return 1;
    }
    s_bitmap_dc = CreateCompatibleDC(s_window_dc);
    SelectObject(s_bitmap_dc, s_bitmap);

    ShowWindow(s_window, SW_SHOW);
    UpdateWindow(s_window);

    /* LVGL runs on its own thread so the message pump never depends on it.
     *
     * The old single-thread loop interleaved PeekMessage with lv_timer_handler,
     * which meant a wedged UI (one draw call that never returns) also stopped
     * message dispatch - the window froze and clicking X did nothing, so the
     * only way out was rebooting. With the pump on this thread and LVGL on the
     * worker, closing the window always works; LW_HOST_WINDOW_MAX_SECONDS is
     * only the backstop for a window nobody is looking at. */
    HANDLE pump = CreateThread(NULL, 0, ui_thread, NULL, 0, NULL);
    if (pump == NULL) {
        printf("cannot start the UI thread\n");
    }

    ULONGLONG idle_deadline = GetTickCount64() + (ULONGLONG)LW_HOST_WINDOW_MAX_SECONDS * 1000u;

    MSG msg;
    while (s_running) {
        if (MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT) == WAIT_OBJECT_0) {
            while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    s_running = 0;
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageA(&msg);
            }
        }
        if (GetTickCount64() > idle_deadline) {
            printf("window closed itself after %d s\n", LW_HOST_WINDOW_MAX_SECONDS);
            PostMessageA(s_window, WM_CLOSE, 0, 0);
            break;
        }
    }

    s_running = 0;
    if (pump) {
        WaitForSingleObject(pump, 3000);
        CloseHandle(pump);
    }

    DeleteDC(s_bitmap_dc);
    DeleteObject(s_bitmap);
    ReleaseDC(s_window, s_window_dc);
    return 0;
}
