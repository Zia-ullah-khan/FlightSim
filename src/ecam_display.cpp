#include "ecam_display.h"

#include <cstdio>
#include <cstring>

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

static void DrawPageTabs(HDC hdc, int width, int y, ECAMPage page, HFONT font) {
    const char* names[ECAM_PAGE_COUNT] = { "ENG", "FUEL", "HYD", "ELEC", "COND", "WHEEL", "STS" };
    int x = 36;
    for (int i = 0; i < ECAM_PAGE_COUNT; ++i) {
        COLORREF c = (i == (int)page) ? RGB(0, 255, 120) : RGB(110, 130, 120);
        DrawTextCentered(hdc, x, y, names[i], c, font);
        x += 72;
    }

    DrawTextCentered(hdc, width - 120, y, "1-7: PAGES", RGB(100, 120, 120), font);
}

static void DrawEnginePage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "ENGINE", RGB(190, 200, 200), fontSmall);

    for (int eng = 0; eng < 2; ++eng) {
        int x = (eng == 0) ? width / 4 : (width * 3 / 4);

        char v[64];
        sprintf_s(v, "N1 %.1f%%", d.n1Pct[eng]);
        DrawTextCentered(hdc, x, 110, v, RGB(0, 245, 90), fontLarge);

        sprintf_s(v, "EGT %.0f C", d.egtC[eng]);
        DrawTextCentered(hdc, x, 165, v, RGB(0, 245, 90), fontSmall);

        sprintf_s(v, "N2 %.1f%%", d.n2Pct[eng]);
        DrawTextCentered(hdc, x, 215, v, RGB(0, 245, 90), fontSmall);

        sprintf_s(v, "FF %.0f PPH", d.fuelFlowPph[eng]);
        DrawTextCentered(hdc, x, 255, v, RGB(0, 245, 90), fontSmall);

        sprintf_s(v, "OIL P %.0f PSI", d.oilPressPsi[eng]);
        DrawTextCentered(hdc, x, 305, v, RGB(0, 220, 160), fontSmall);

        sprintf_s(v, "OIL T %.0f C", d.oilTempC[eng]);
        DrawTextCentered(hdc, x, 345, v, RGB(0, 220, 160), fontSmall);
    }
}

static void DrawFuelPage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "FUEL", RGB(190, 200, 200), fontSmall);

    char t[64];
    sprintf_s(t, "FOB %.0f KG", d.fuelTotalKg);
    DrawTextCentered(hdc, width / 2, 120, t, RGB(0, 245, 90), fontLarge);

    sprintf_s(t, "LEFT %.0f KG", d.fuelLeftKg);
    DrawTextCentered(hdc, width / 3, 200, t, RGB(0, 245, 90), fontSmall);

    sprintf_s(t, "RIGHT %.0f KG", d.fuelRightKg);
    DrawTextCentered(hdc, width * 2 / 3, 200, t, RGB(0, 245, 90), fontSmall);

    DrawTextCentered(hdc, width / 2, 280, "CROSSFEED: AUTO", RGB(110, 200, 160), fontSmall);
    DrawTextCentered(hdc, width / 2, 320, "FUEL TEMP / IMBALANCE MONITORED", RGB(110, 140, 130), fontSmall);
}

static void DrawHydPage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "HYD", RGB(190, 200, 200), fontSmall);

    char txt[64];
    sprintf_s(txt, "GREEN  P %.0f PSI  Q %.0f%%", d.hydPressurePsi[0], d.hydQtyPct[0]);
    DrawTextCentered(hdc, width / 2, 150, txt, RGB(0, 245, 90), fontSmall);

    sprintf_s(txt, "YELLOW P %.0f PSI  Q %.0f%%", d.hydPressurePsi[1], d.hydQtyPct[1]);
    DrawTextCentered(hdc, width / 2, 210, txt, RGB(0, 245, 90), fontSmall);

    DrawTextCentered(hdc, width / 2, 290, "PTU: AUTO", RGB(110, 200, 160), fontLarge);
}

static void DrawElecPage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "ELEC", RGB(190, 200, 200), fontSmall);

    char txt[64];
    sprintf_s(txt, "MAIN BUS %.1f V  %.1f A", d.mainBusVolts, d.mainBusAmps);
    DrawTextCentered(hdc, width / 2, 140, txt, RGB(0, 245, 90), fontLarge);

    sprintf_s(txt, "GEN1 %s   GEN2 %s", d.genActive[0] > 0.5 ? "ON" : "OFF", d.genActive[1] > 0.5 ? "ON" : "OFF");
    DrawTextCentered(hdc, width / 2, 220, txt, RGB(0, 245, 90), fontSmall);

    sprintf_s(txt, "BAT LOAD %.1f", d.batteryLoad);
    DrawTextCentered(hdc, width / 2, 280, txt, RGB(110, 200, 160), fontSmall);
}

static void DrawCondPage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "COND", RGB(190, 200, 200), fontSmall);

    char txt[64];
    sprintf_s(txt, "OAT %.1f C", d.ambientTempC);
    DrawTextCentered(hdc, width / 2, 140, txt, RGB(0, 245, 90), fontLarge);

    sprintf_s(txt, "CAB ALT %.0f FT", d.cabinAltFt);
    DrawTextCentered(hdc, width / 2, 220, txt, RGB(0, 245, 90), fontSmall);

    sprintf_s(txt, "CAB VS %.0f FPM", d.cabinVsFpm);
    DrawTextCentered(hdc, width / 2, 270, txt, RGB(0, 245, 90), fontSmall);
}

static void DrawWheelPage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "WHEEL", RGB(190, 200, 200), fontSmall);

    char txt[64];
    sprintf_s(txt, "GEAR N %.0f%%  L %.0f%%  R %.0f%%", d.gearNosePct, d.gearLeftPct, d.gearRightPct);
    DrawTextCentered(hdc, width / 2, 140, txt, RGB(0, 245, 90), fontLarge);

    sprintf_s(txt, "FLAPS IDX %.0f", d.flapHandle);
    DrawTextCentered(hdc, width / 2, 220, txt, RGB(0, 245, 90), fontSmall);

    sprintf_s(txt, "SPOILERS %.0f%%", d.spoilerHandlePct);
    DrawTextCentered(hdc, width / 2, 260, txt, RGB(0, 245, 90), fontSmall);

    DrawTextCentered(hdc, width / 2, 310, d.parkBrake > 0.5 ? "PARK BRK ON" : "PARK BRK OFF", d.parkBrake > 0.5 ? RGB(0, 245, 90) : RGB(150, 150, 150), fontSmall);
}

static void DrawStatusPage(HDC hdc, int width, int height, const ECAMRenderData& d, HFONT fontLarge, HFONT fontSmall) {
    (void)height;
    DrawTextCentered(hdc, width / 2, 58, "STATUS", RGB(190, 200, 200), fontSmall);

    char txt[96];
    sprintf_s(txt, "AP %s  FD %s  A/THR %s", (d.ap1 > 0.5 || d.ap2 > 0.5) ? "ON" : "OFF", d.fd > 0.5 ? "ON" : "OFF", d.athr > 0.5 ? "ON" : "OFF");
    DrawTextCentered(hdc, width / 2, 140, txt, RGB(0, 245, 90), fontSmall);

    sprintf_s(txt, "SEL ALT %.0f", d.selectedAlt);
    DrawTextCentered(hdc, width / 2, 210, txt, RGB(0, 245, 90), fontLarge);

    sprintf_s(txt, "SEL HDG %.0f  SPD %.0f  VS %.0f", d.selectedHdg, d.selectedSpd, d.selectedVs);
    DrawTextCentered(hdc, width / 2, 280, txt, RGB(0, 245, 90), fontSmall);
}

void PaintECAMDisplay(HWND hwnd, HDC hdc, const ECAMRenderData& data, bool simConnected, ECAMPage page) {
    RECT client = {};
    GetClientRect(hwnd, &client);

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(20, 22, 20));
    FillRect(memDC, &client, bg);
    DeleteObject(bg);

    HPEN linePen = CreatePen(PS_SOLID, 1, RGB(90, 95, 90));
    HPEN oldPen = (HPEN)SelectObject(memDC, linePen);
    MoveToEx(memDC, 20, 84, nullptr);
    LineTo(memDC, client.right - 20, 84);

    HFONT fontLarge = CreateFontA(28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");
    HFONT fontSmall = CreateFontA(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");

    DrawPageTabs(memDC, client.right, 26, page, fontSmall);

    switch (page) {
    case ECAM_PAGE_ENG:
        DrawEnginePage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    case ECAM_PAGE_FUEL:
        DrawFuelPage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    case ECAM_PAGE_HYD:
        DrawHydPage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    case ECAM_PAGE_ELEC:
        DrawElecPage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    case ECAM_PAGE_COND:
        DrawCondPage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    case ECAM_PAGE_WHEEL:
        DrawWheelPage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    case ECAM_PAGE_STATUS:
    default:
        DrawStatusPage(memDC, client.right, client.bottom, data, fontLarge, fontSmall);
        break;
    }

    if (!simConnected) {
        DrawTextCentered(memDC, client.right / 2, client.bottom - 24, "Waiting for SimConnect...", RGB(255, 180, 90), fontSmall);
    }

    SelectObject(memDC, oldPen);
    DeleteObject(linePen);
    DeleteObject(fontSmall);
    DeleteObject(fontLarge);

    BitBlt(hdc, 0, 0, client.right, client.bottom, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

const char* GetECAMPageName(ECAMPage page) {
    switch (page) {
    case ECAM_PAGE_ENG: return "ENG";
    case ECAM_PAGE_FUEL: return "FUEL";
    case ECAM_PAGE_HYD: return "HYD";
    case ECAM_PAGE_ELEC: return "ELEC";
    case ECAM_PAGE_COND: return "COND";
    case ECAM_PAGE_WHEEL: return "WHEEL";
    case ECAM_PAGE_STATUS: return "STS";
    default: return "ECAM";
    }
}
