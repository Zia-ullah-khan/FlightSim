#include "nav_display.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static double Normalize360(double value) {
    while (value < 0.0) {
        value += 360.0;
    }
    while (value >= 360.0) {
        value -= 360.0;
    }
    return value;
}

static void DrawTextCentered(HDC hdc, int x, int y, const char* text, COLORREF color, HFONT font) {
    COLORREF oldColor = SetTextColor(hdc, color);
    int oldMode = SetBkMode(hdc, TRANSPARENT);
    HFONT oldFont = (HFONT)SelectObject(hdc, font);

    SIZE size = {};
    GetTextExtentPoint32A(hdc, text, (int)strlen(text), &size);
    TextOutA(hdc, x - (size.cx / 2), y - (size.cy / 2), text, (int)strlen(text));

    SelectObject(hdc, oldFont);
    SetBkMode(hdc, oldMode);
    SetTextColor(hdc, oldColor);
}

void PaintNavigationDisplay(HWND hwnd, HDC hdc, const NDRenderData& data, bool simConnected) {
    RECT client = {};
    GetClientRect(hwnd, &client);

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(5, 10, 16));
    FillRect(memDC, &client, bg);
    DeleteObject(bg);

    HFONT fontSmall = CreateFontA(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");
    HFONT fontTiny = CreateFontA(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");

    int cx = client.right / 2;
    int cy = client.bottom - 110;
    int radius = (client.right < client.bottom ? client.right : client.bottom) / 2 - 90;
    if (radius < 220) {
        radius = 220;
    }

    auto DrawUpperRing = [&](int r) {
        POINT pts[73] = {};
        for (int i = 0; i <= 72; ++i) {
            double deg = 180.0 + (180.0 * i / 72.0);
            double rad = deg * 3.14159265358979323846 / 180.0;
            pts[i].x = cx + (int)(cos(rad) * r);
            pts[i].y = cy + (int)(sin(rad) * r);
        }
        Polyline(memDC, pts, 73);
    };

    HPEN arcPen = CreatePen(PS_SOLID, 2, RGB(220, 220, 220));
    HPEN oldPen = (HPEN)SelectObject(memDC, arcPen);
    DrawUpperRing(radius);

    const double hdg = Normalize360(data.headingDeg);
    for (int d = -60; d <= 60; d += 5) {
        double markDeg = (double)d;
        double rad = (markDeg - 90.0) * 3.14159265358979323846 / 180.0;
        int r1 = radius - ((d % 10 == 0) ? 16 : 10);
        int r2 = radius;
        int x1 = cx + (int)(cos(rad) * r1);
        int y1 = cy + (int)(sin(rad) * r1);
        int x2 = cx + (int)(cos(rad) * r2);
        int y2 = cy + (int)(sin(rad) * r2);
        MoveToEx(memDC, x1, y1, nullptr);
        LineTo(memDC, x2, y2);

        if (d % 10 == 0) {
            int labelHdg = ((int)Normalize360(hdg + d)) / 10;
            char label[8];
            sprintf_s(label, "%d", labelHdg);
            int lx = cx + (int)(cos(rad) * (radius + 20));
            int ly = cy + (int)(sin(rad) * (radius + 20));
            DrawTextCentered(memDC, lx, ly, label, RGB(210, 210, 210), fontTiny);
        }
    }

    HPEN ringPen = CreatePen(PS_DASH, 1, RGB(130, 140, 150));
    SelectObject(memDC, ringPen);
    DrawUpperRing(radius * 3 / 4);
    DrawUpperRing(radius / 2);
    DrawUpperRing(radius / 4);

    HPEN trackPen = CreatePen(PS_SOLID, 2, RGB(0, 255, 90));
    SelectObject(memDC, trackPen);
    MoveToEx(memDC, cx, cy - 8, nullptr);
    LineTo(memDC, cx, cy - radius + 8);

    double bugDelta = Normalize360(data.selectedHeadingDeg - hdg);
    if (bugDelta > 180.0) {
        bugDelta -= 360.0;
    }
    if (bugDelta >= -70.0 && bugDelta <= 70.0) {
        double bugRad = (bugDelta - 90.0) * 3.14159265358979323846 / 180.0;
        int bx = cx + (int)(cos(bugRad) * (radius - 8));
        int by = cy + (int)(sin(bugRad) * (radius - 8));
        HPEN bugPen = CreatePen(PS_SOLID, 2, RGB(0, 255, 90));
        SelectObject(memDC, bugPen);
        Rectangle(memDC, bx - 6, by - 8, bx + 6, by + 2);
        DeleteObject(bugPen);
    }

    HPEN aircraftPen = CreatePen(PS_SOLID, 3, RGB(232, 180, 12));
    SelectObject(memDC, aircraftPen);
    MoveToEx(memDC, cx - 24, cy, nullptr);
    LineTo(memDC, cx + 24, cy);
    MoveToEx(memDC, cx, cy - 8, nullptr);
    LineTo(memDC, cx, cy + 12);

    char gsTas[64];
    sprintf_s(gsTas, "GS %.0f TAS %.0f", data.groundSpeedKt, data.trueAirspeedKt);
    DrawTextCentered(memDC, 90, 22, gsTas, RGB(0, 240, 80), fontSmall);

    char hdgText[32];
    sprintf_s(hdgText, "%03.0f", hdg);
    DrawTextCentered(memDC, cx, 26, hdgText, RGB(220, 220, 220), fontSmall);

    DrawTextCentered(memDC, client.right - 48, 20, "NM", RGB(0, 155, 170), fontTiny);
    DrawTextCentered(memDC, client.right - 48, cy - (radius / 4), "2.5", RGB(0, 155, 170), fontTiny);
    DrawTextCentered(memDC, client.right - 48, cy - (radius / 2), "5", RGB(0, 155, 170), fontTiny);
    DrawTextCentered(memDC, client.right - 48, cy - (radius * 3 / 4), "7.5", RGB(0, 155, 170), fontTiny);

    if (!simConnected) {
        DrawTextCentered(memDC, cx, client.bottom - 26, "Waiting for SimConnect...", RGB(255, 190, 107), fontTiny);
    }

    SelectObject(memDC, oldPen);
    DeleteObject(aircraftPen);
    DeleteObject(trackPen);
    DeleteObject(ringPen);
    DeleteObject(arcPen);
    DeleteObject(fontTiny);
    DeleteObject(fontSmall);

    BitBlt(hdc, 0, 0, client.right, client.bottom, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}
