#include "pfd_app.h"
#include "nav_display.h"
#include "ecam_display.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "SimConnect.h"

HANDLE hSimConnect = nullptr;
HWND gMainWindow = nullptr;
HWND gNavWindow = nullptr;
HWND gEcamWindow = nullptr;
bool gSimConnected = false;

struct FlightData {
    double altitudeFt;
    double airspeedKt;
    double pitchDeg;
    double bankDeg;
    double headingDeg;
    double verticalSpeedFpm;
    double groundSpeedKt;
    double trueAirspeedKt;

    double radioAltFt;
    double baroInHg;
    double minsBaroFt;

    double nav1Cdi;
    double nav1Gsi;
    double navHasLocalizer;
    double navHasGlideslope;

    double apMaster;
    double apMaster1;
    double apMaster2;
    double fdActive;
    double apHeadingLock;
    double apNav1Lock;
    double apApproachHold;
    double apAltLock;
    double apVsHold;
    double apSpeedHold;
    double apMachHold;

    double apHeadingBugDeg;
    double apSelectedAltFt;
    double apSelectedVsFpm;
    double apSelectedKias;

    double engN1Pct1;
    double engN1Pct2;
    double engN2Pct1;
    double engN2Pct2;
    double engEgtC1;
    double engEgtC2;
    double fuelFlowPph1;
    double fuelFlowPph2;
    double oilPressPsi1;
    double oilPressPsi2;
    double oilTempC1;
    double oilTempC2;

    double fuelTotalWeightLbs;
    double fuelTankLeftMainGal;
    double fuelTankRightMainGal;
    double fuelWeightPerGalLbs;

    double hydPressure1Psi;
    double hydPressure2Psi;
    double hydReservoirPct1;
    double hydReservoirPct2;

    double mainBusVolts;
    double mainBusAmps;
    double genActive1;
    double genActive2;
    double batteryLoad;

    double ambientTempC;
    double cabinAltFt;
    double cabinVsFpm;

    double gearCenterPct;
    double gearLeftPct;
    double gearRightPct;
    double flapHandleIndex;
    double spoilerHandlePct;
    double parkBrake;
    double athrArmed;
};

FlightData gFlightData = {};
FlightData gPrevFlightData = {};
bool gHavePrevSample = false;
ULONGLONG gPrevSampleTickMs = 0;
double gIasTrendKtPerSec = 0.0;
ECAMPage gEcamPage = ECAM_PAGE_ENG;

enum DATA_DEFINE_ID {
    DEFINITION_PFD,
};

enum DATA_REQUEST_ID {
    REQUEST_PFD,
};

static int ClampInt(int value, int lo, int hi) {
    if (value < lo) {
        return lo;
    }
    if (value > hi) {
        return hi;
    }
    return value;
}

static double ClampDouble(double value, double lo, double hi) {
    if (value < lo) {
        return lo;
    }
    if (value > hi) {
        return hi;
    }
    return value;
}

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

static void DrawTrendVector(HDC hdc, int x, int centerY, int width, int pixels, COLORREF color) {
    if (pixels == 0) {
        return;
    }

    HPEN pen = CreatePen(PS_SOLID, 2, color);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);

    int targetY = centerY - pixels;
    MoveToEx(hdc, x, centerY, nullptr);
    LineTo(hdc, x, targetY);

    MoveToEx(hdc, x - (width / 2), targetY, nullptr);
    LineTo(hdc, x + (width / 2), targetY);

    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

static void DrawAttitudeSphere(HDC hdc, int cx, int cy, int radius, const FlightData& d) {
    HRGN clip = CreateEllipticRgn(cx - radius, cy - radius, cx + radius, cy + radius);
    SelectClipRgn(hdc, clip);

    int oldMode = SetGraphicsMode(hdc, GM_ADVANCED);

    const double bankRad = d.bankDeg * 3.14159265358979323846 / 180.0;
    const float c = (float)cos(bankRad);
    const float s = (float)sin(bankRad);
    const float pitchPx = (float)(d.pitchDeg * 4.0);

    XFORM xf = {};
    xf.eM11 = c;
    xf.eM12 = s;
    xf.eM21 = -s;
    xf.eM22 = c;
    xf.eDx = (float)cx;
    xf.eDy = (float)(cy + pitchPx);

    SetWorldTransform(hdc, &xf);

    RECT sky = { -2000, -2000, 2000, 0 };
    RECT ground = { -2000, 0, 2000, 2000 };

    HBRUSH skyBrush = CreateSolidBrush(RGB(48, 108, 188));
    HBRUSH groundBrush = CreateSolidBrush(RGB(117, 67, 38));
    FillRect(hdc, &sky, skyBrush);
    FillRect(hdc, &ground, groundBrush);

    HPEN horizonPen = CreatePen(PS_SOLID, 2, RGB(238, 238, 238));
    HPEN oldPen = (HPEN)SelectObject(hdc, horizonPen);
    MoveToEx(hdc, -1500, 0, nullptr);
    LineTo(hdc, 1500, 0);

    HPEN pitchPen = CreatePen(PS_SOLID, 1, RGB(242, 242, 242));
    SelectObject(hdc, pitchPen);
    for (int p = -30; p <= 30; p += 5) {
        if (p == 0) {
            continue;
        }
        int y = -p * 4;
        int len = (p % 10 == 0) ? 120 : 70;
        MoveToEx(hdc, -len / 2, y, nullptr);
        LineTo(hdc, len / 2, y);
    }

    ModifyWorldTransform(hdc, nullptr, MWT_IDENTITY);
    SetGraphicsMode(hdc, oldMode);
    SelectClipRgn(hdc, nullptr);

    DeleteObject(clip);
    DeleteObject(pitchPen);
    DeleteObject(horizonPen);
    DeleteObject(skyBrush);
    DeleteObject(groundBrush);
    SelectObject(hdc, oldPen);

    HPEN bezel = CreatePen(PS_SOLID, 4, RGB(24, 24, 24));
    HBRUSH hollow = (HBRUSH)GetStockObject(HOLLOW_BRUSH);
    HPEN oldFramePen = (HPEN)SelectObject(hdc, bezel);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, hollow);
    Ellipse(hdc, cx - radius, cy - radius, cx + radius, cy + radius);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldFramePen);
    DeleteObject(bezel);

    HPEN bankScalePen = CreatePen(PS_SOLID, 2, RGB(238, 238, 238));
    HPEN oldBankPen = (HPEN)SelectObject(hdc, bankScalePen);
    for (int a = -60; a <= 60; a += 10) {
        double rad = (a - 90) * 3.14159265358979323846 / 180.0;
        int r1 = radius - ((a % 30 == 0) ? 6 : 12);
        int r2 = radius - 2;
        int x1 = cx + (int)(cos(rad) * r1);
        int y1 = cy + (int)(sin(rad) * r1);
        int x2 = cx + (int)(cos(rad) * r2);
        int y2 = cy + (int)(sin(rad) * r2);
        MoveToEx(hdc, x1, y1, nullptr);
        LineTo(hdc, x2, y2);
    }

    POINT marker[3] = {
        { cx, cy - radius + 8 },
        { cx - 8, cy - radius + 24 },
        { cx + 8, cy - radius + 24 },
    };
    HBRUSH markerBrush = CreateSolidBrush(RGB(255, 216, 0));
    HBRUSH oldMarkerBrush = (HBRUSH)SelectObject(hdc, markerBrush);
    Polygon(hdc, marker, 3);
    SelectObject(hdc, oldMarkerBrush);
    DeleteObject(markerBrush);

    SelectObject(hdc, oldBankPen);
    DeleteObject(bankScalePen);

    HPEN aircraftPen = CreatePen(PS_SOLID, 3, RGB(214, 215, 68));
    HPEN oldAircraftPen = (HPEN)SelectObject(hdc, aircraftPen);
    MoveToEx(hdc, cx - 90, cy, nullptr);
    LineTo(hdc, cx - 20, cy);
    MoveToEx(hdc, cx + 20, cy, nullptr);
    LineTo(hdc, cx + 90, cy);
    MoveToEx(hdc, cx - 20, cy, nullptr);
    LineTo(hdc, cx - 4, cy + 12);
    LineTo(hdc, cx + 4, cy + 12);
    LineTo(hdc, cx + 20, cy);
    SelectObject(hdc, oldAircraftPen);
    DeleteObject(aircraftPen);
}

static void DrawIlsDiamonds(HDC hdc, int cx, int cy, int radius, const FlightData& d) {
    HPEN scalePen = CreatePen(PS_SOLID, 1, RGB(232, 232, 232));
    HPEN oldPen = (HPEN)SelectObject(hdc, scalePen);
    HBRUSH hollow = (HBRUSH)GetStockObject(HOLLOW_BRUSH);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, hollow);

    const int locY = cy + radius - 38;
    const int gsX = cx + radius - 24;

    for (int i = -2; i <= 2; ++i) {
        Ellipse(hdc, cx + (i * 20) - 2, locY - 2, cx + (i * 20) + 2, locY + 2);
        Ellipse(hdc, gsX - 2, cy + (i * 20) - 2, gsX + 2, cy + (i * 20) + 2);
    }

    if (d.navHasLocalizer > 0.5) {
        double cdiNorm = ClampDouble(d.nav1Cdi / 127.0, -1.0, 1.0);
        int dx = (int)(cdiNorm * 40.0);
        POINT diamond[4] = {
            { cx + dx, locY - 8 },
            { cx + dx - 7, locY },
            { cx + dx, locY + 8 },
            { cx + dx + 7, locY },
        };
        HBRUSH magenta = CreateSolidBrush(RGB(255, 70, 220));
        HBRUSH oldD = (HBRUSH)SelectObject(hdc, magenta);
        Polygon(hdc, diamond, 4);
        SelectObject(hdc, oldD);
        DeleteObject(magenta);
    }

    if (d.navHasGlideslope > 0.5) {
        double gsiNorm = ClampDouble(d.nav1Gsi / 127.0, -1.0, 1.0);
        int dy = (int)(-gsiNorm * 40.0);
        POINT diamond[4] = {
            { gsX, cy + dy - 8 },
            { gsX - 7, cy + dy },
            { gsX, cy + dy + 8 },
            { gsX + 7, cy + dy },
        };
        HBRUSH magenta = CreateSolidBrush(RGB(255, 70, 220));
        HBRUSH oldD = (HBRUSH)SelectObject(hdc, magenta);
        Polygon(hdc, diamond, 4);
        SelectObject(hdc, oldD);
        DeleteObject(magenta);
    }

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(scalePen);
}

static void DrawTape(HDC hdc, int x, int y, int width, int height, double value, int majorStep, COLORREF textColor, HFONT font, const char* unitLabel) {
    RECT box = { x, y, x + width, y + height };
    HBRUSH bg = CreateSolidBrush(RGB(12, 18, 22));
    FillRect(hdc, &box, bg);
    DeleteObject(bg);

    HPEN border = CreatePen(PS_SOLID, 2, RGB(90, 98, 106));
    HPEN oldPen = (HPEN)SelectObject(hdc, border);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
    Rectangle(hdc, x, y, x + width, y + height);

    const int centerY = y + (height / 2);
    const int pxPerUnit = 2;
    int rounded = (int)value;
    int start = rounded - 60;
    int end = rounded + 60;

    HFONT oldFont = (HFONT)SelectObject(hdc, font);
    int oldBk = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldColor = SetTextColor(hdc, textColor);

    for (int mark = start; mark <= end; ++mark) {
        int dy = (int)((value - mark) * pxPerUnit);
        int yy = centerY + dy;
        if (yy < y + 6 || yy > y + height - 6) {
            continue;
        }

        if (majorStep > 0 && (mark % majorStep) == 0) {
            MoveToEx(hdc, x + width - 26, yy, nullptr);
            LineTo(hdc, x + width - 4, yy);

            char label[16];
            sprintf_s(label, "%d", mark);
            TextOutA(hdc, x + 6, yy - 8, label, (int)strlen(label));
        } else if (majorStep > 1 && (mark % (majorStep / 2)) == 0) {
            MoveToEx(hdc, x + width - 18, yy, nullptr);
            LineTo(hdc, x + width - 4, yy);
        }
    }

    RECT readout = { x + 2, centerY - 18, x + width - 2, centerY + 18 };
    HBRUSH readoutBg = CreateSolidBrush(RGB(26, 36, 42));
    FillRect(hdc, &readout, readoutBg);
    DeleteObject(readoutBg);

    HPEN readoutBorder = CreatePen(PS_SOLID, 1, RGB(209, 214, 220));
    SelectObject(hdc, readoutBorder);
    Rectangle(hdc, readout.left, readout.top, readout.right, readout.bottom);
    DeleteObject(readoutBorder);

    char valueStr[24];
    sprintf_s(valueStr, "%0.0f", value);
    DrawTextCentered(hdc, x + (width / 2), centerY - 2, valueStr, RGB(240, 248, 255), font);
    DrawTextCentered(hdc, x + (width / 2), y + height + 14, unitLabel, RGB(138, 189, 211), font);

    SetTextColor(hdc, oldColor);
    SetBkMode(hdc, oldBk);
    SelectObject(hdc, oldFont);

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(border);
}

static const char* GetLateralMode(const FlightData& d) {
    if (d.apApproachHold > 0.5 && d.navHasLocalizer > 0.5) {
        return "LOC*";
    }
    if (d.apNav1Lock > 0.5) {
        return "NAV";
    }
    if (d.apHeadingLock > 0.5) {
        return "HDG";
    }
    return "ROL";
}

static const char* GetVerticalMode(const FlightData& d) {
    if (d.apApproachHold > 0.5 && d.navHasGlideslope > 0.5) {
        return "G/S*";
    }
    if (d.apAltLock > 0.5) {
        return "ALT";
    }
    if (d.apVsHold > 0.5) {
        return "V/S";
    }
    return "PITCH";
}

static const char* GetThrustMode(const FlightData& d) {
    if (d.apMachHold > 0.5) {
        return "MACH";
    }
    if (d.apSpeedHold > 0.5) {
        return "SPD";
    }
    return "THR";
}

static void PaintPFD(HWND hwnd, HDC hdc) {
    RECT client = {};
    GetClientRect(hwnd, &client);

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(6, 10, 14));
    FillRect(memDC, &client, bg);
    DeleteObject(bg);

    int centerX = client.right / 2;
    int centerY = client.bottom / 2 + 20;
    int radius = (client.bottom < client.right ? client.bottom : client.right) / 3;
    if (radius < 140) {
        radius = 140;
    }

    DrawAttitudeSphere(memDC, centerX, centerY, radius, gFlightData);
    DrawIlsDiamonds(memDC, centerX, centerY, radius, gFlightData);

    HFONT fontLarge = CreateFontA(30, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");
    HFONT fontSmall = CreateFontA(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");
    HFONT fontTiny = CreateFontA(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, VARIABLE_PITCH, "Consolas");

    RECT fmaStrip = { 70, 10, client.right - 70, 52 };
    HBRUSH fmaBg = CreateSolidBrush(RGB(8, 22, 22));
    FillRect(memDC, &fmaStrip, fmaBg);
    DeleteObject(fmaBg);

    HPEN fmaBorder = CreatePen(PS_SOLID, 1, RGB(33, 95, 95));
    HPEN oldFmaPen = (HPEN)SelectObject(memDC, fmaBorder);
    MoveToEx(memDC, fmaStrip.left, fmaStrip.bottom, nullptr);
    LineTo(memDC, fmaStrip.right, fmaStrip.bottom);
    DeleteObject(fmaBorder);
    SelectObject(memDC, oldFmaPen);

    DrawTextCentered(memDC, 130, 31, GetThrustMode(gFlightData), RGB(82, 225, 118), fontSmall);
    DrawTextCentered(memDC, 260, 31, GetVerticalMode(gFlightData), RGB(82, 225, 118), fontSmall);
    DrawTextCentered(memDC, 380, 31, GetLateralMode(gFlightData), RGB(82, 225, 118), fontSmall);

    char apState[32];
    bool ap1On = (gFlightData.apMaster1 > 0.5);
    bool ap2On = (gFlightData.apMaster2 > 0.5);
    if (ap1On && ap2On) {
        sprintf_s(apState, "AP1+2 ON");
    } else if (ap1On) {
        sprintf_s(apState, "AP1 ON");
    } else if (ap2On) {
        sprintf_s(apState, "AP2 ON");
    } else if (gFlightData.apMaster > 0.5) {
        sprintf_s(apState, "AP ON");
    } else {
        sprintf_s(apState, "AP OFF");
    }
    DrawTextCentered(memDC, client.right - 110, 24, apState, (ap1On || ap2On || gFlightData.apMaster > 0.5) ? RGB(89, 255, 150) : RGB(255, 194, 85), fontSmall);
    DrawTextCentered(memDC, client.right - 110, 44, gFlightData.fdActive > 0.5 ? "FD ON" : "FD OFF", gFlightData.fdActive > 0.5 ? RGB(89, 255, 150) : RGB(180, 180, 180), fontTiny);

    char hdg[48];
    sprintf_s(hdg, "HDG %03.0f  SEL %03.0f", Normalize360(gFlightData.headingDeg), Normalize360(gFlightData.apHeadingBugDeg));
    DrawTextCentered(memDC, centerX, 66, hdg, RGB(80, 220, 228), fontSmall);

    int tapeTop = centerY - radius + 20;
    int tapeHeight = radius * 2 - 40;

    int iasTapeX = centerX - radius - 110;
    int altTapeX = centerX + radius + 20;

    DrawTape(memDC, iasTapeX, tapeTop, 90, tapeHeight,
             gFlightData.airspeedKt, 10, RGB(226, 233, 238), fontSmall, "KT");
    DrawTape(memDC, altTapeX, tapeTop, 90, tapeHeight,
             gFlightData.altitudeFt, 100, RGB(226, 233, 238), fontSmall, "FT");

    RECT selectedAltBox = { altTapeX - 20, tapeTop - 34, altTapeX + 110, tapeTop - 8 };
    HBRUSH selectedAltBg = CreateSolidBrush(RGB(17, 25, 31));
    FillRect(memDC, &selectedAltBox, selectedAltBg);
    DeleteObject(selectedAltBg);
    HPEN selectedAltBorder = CreatePen(PS_SOLID, 1, RGB(90, 209, 240));
    HPEN oldSelPen = (HPEN)SelectObject(memDC, selectedAltBorder);
    HBRUSH oldSelBrush = (HBRUSH)SelectObject(memDC, GetStockObject(HOLLOW_BRUSH));
    Rectangle(memDC, selectedAltBox.left, selectedAltBox.top, selectedAltBox.right, selectedAltBox.bottom);
    SelectObject(memDC, oldSelBrush);
    SelectObject(memDC, oldSelPen);
    DeleteObject(selectedAltBorder);

    char selectedAltText[32];
    sprintf_s(selectedAltText, "ALT %05.0f", gFlightData.apSelectedAltFt);
    DrawTextCentered(memDC, (selectedAltBox.left + selectedAltBox.right) / 2, (selectedAltBox.top + selectedAltBox.bottom) / 2, selectedAltText, RGB(90, 209, 240), fontTiny);

    int centerTapeY = tapeTop + (tapeHeight / 2);

    int iasTrendPx = ClampInt((int)(gIasTrendKtPerSec * 10.0 * 2.0), -90, 90);
    DrawTrendVector(memDC, iasTapeX + 76, centerTapeY, 14, iasTrendPx, RGB(0, 255, 255));

    int altTrendPx = ClampInt((int)((gFlightData.verticalSpeedFpm / 60.0) * 10.0 * 2.0), -120, 120);
    DrawTrendVector(memDC, altTapeX + 14, centerTapeY, 14, altTrendPx, RGB(0, 255, 255));

    char vs[32];
    sprintf_s(vs, "V/S %+.0f", gFlightData.verticalSpeedFpm);
    DrawTextCentered(memDC, centerX + radius + 70, centerY + radius + 26, vs, RGB(125, 216, 223), fontSmall);

    char radioAlt[48];
    double raShown = gFlightData.radioAltFt;
    if (raShown < 0.0) {
        raShown = 0.0;
    }
    sprintf_s(radioAlt, "RA %0.0f", raShown);
    COLORREF raColor = (raShown < 400.0) ? RGB(86, 255, 125) : RGB(205, 210, 220);
    DrawTextCentered(memDC, centerX, centerY + radius + 28, radioAlt, raColor, fontLarge);

    char baro[48];
    sprintf_s(baro, "BARO %.2f", gFlightData.baroInHg);
    DrawTextCentered(memDC, centerX + radius + 70, centerY + radius - 4, baro, RGB(205, 210, 220), fontTiny);

    char mins[48];
    sprintf_s(mins, "MINS %0.0f", gFlightData.minsBaroFt);
    DrawTextCentered(memDC, centerX + radius + 70, centerY + radius + 14, mins, RGB(205, 210, 220), fontTiny);

    if (gFlightData.minsBaroFt > 0.0 && raShown > 0.0 && raShown <= gFlightData.minsBaroFt) {
        DrawTextCentered(memDC, centerX, centerY + radius + 58, "MINIMUMS", RGB(255, 167, 74), fontSmall);
    }

    char managed[64];
    sprintf_s(managed, "ALT SEL %0.0f  VS SEL %+.0f  SPD SEL %0.0f", gFlightData.apSelectedAltFt, gFlightData.apSelectedVsFpm, gFlightData.apSelectedKias);
    DrawTextCentered(memDC, centerX, client.bottom - 28, managed, RGB(136, 186, 205), fontTiny);

    if (!gSimConnected) {
        DrawTextCentered(memDC, centerX, client.bottom - 52, "Waiting for SimConnect OPEN event...", RGB(255, 190, 107), fontSmall);
    }

    DeleteObject(fontTiny);
    DeleteObject(fontSmall);
    DeleteObject(fontLarge);

    BitBlt(hdc, 0, 0, client.right, client.bottom, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

void CALLBACK MyDispatchProc(SIMCONNECT_RECV* pData, DWORD cbData, void* pContext) {
    (void)cbData;
    (void)pContext;

    switch (pData->dwID) {
    case SIMCONNECT_RECV_ID_OPEN:
        gSimConnected = true;

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "INDICATED ALTITUDE", "feet");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AIRSPEED INDICATED", "knots");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "PLANE PITCH DEGREES", "degrees");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "PLANE BANK DEGREES", "degrees");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "PLANE HEADING DEGREES MAGNETIC", "degrees");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "VERTICAL SPEED", "feet per minute");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GPS GROUND SPEED", "knots");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AIRSPEED TRUE", "knots");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "RADIO HEIGHT", "feet");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "KOHLSMAN SETTING HG", "inHg");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "DECISION HEIGHT", "feet");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "NAV CDI:1", "number");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "NAV GSI:1", "number");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "NAV HAS LOCALIZER:1", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "NAV HAS GLIDE SLOPE:1", "Bool");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT MASTER", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT MASTER:1", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT MASTER:2", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT FLIGHT DIRECTOR ACTIVE", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT HEADING LOCK", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT NAV1 LOCK", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT APPROACH HOLD", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT ALTITUDE LOCK", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT VERTICAL HOLD", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT AIRSPEED HOLD", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT MACH HOLD", "Bool");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT HEADING LOCK DIR", "degrees");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT ALTITUDE LOCK VAR", "feet");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT VERTICAL HOLD VAR", "feet per minute");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOPILOT AIRSPEED HOLD VAR", "knots");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "TURB ENG N1:1", "percent");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "TURB ENG N1:2", "percent");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "TURB ENG N2:1", "percent");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "TURB ENG N2:2", "percent");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "ENG EXHAUST GAS TEMPERATURE:1", "celsius");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "ENG EXHAUST GAS TEMPERATURE:2", "celsius");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "TURB ENG FUEL FLOW PPH:1", "pounds per hour");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "TURB ENG FUEL FLOW PPH:2", "pounds per hour");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GENERAL ENG OIL PRESSURE:1", "psi");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GENERAL ENG OIL PRESSURE:2", "psi");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GENERAL ENG OIL TEMPERATURE:1", "celsius");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GENERAL ENG OIL TEMPERATURE:2", "celsius");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "FUEL TOTAL QUANTITY WEIGHT", "pounds");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "FUEL TANK LEFT MAIN QUANTITY", "gallons");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "FUEL TANK RIGHT MAIN QUANTITY", "gallons");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "FUEL WEIGHT PER GALLON", "pounds");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "HYDRAULIC PRESSURE:1", "psi");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "HYDRAULIC PRESSURE:2", "psi");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "HYDRAULIC RESERVOIR PERCENT:1", "percent");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "HYDRAULIC RESERVOIR PERCENT:2", "percent");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "ELECTRICAL MAIN BUS VOLTAGE", "volts");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "ELECTRICAL MAIN BUS AMPS", "amps");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GENERAL ENG GENERATOR ACTIVE:1", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GENERAL ENG GENERATOR ACTIVE:2", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "ELECTRICAL BATTERY LOAD", "number");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AMBIENT TEMPERATURE", "celsius");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "PRESSURIZATION CABIN ALTITUDE", "feet");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "PRESSURIZATION CABIN ALTITUDE RATE", "feet per minute");

        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GEAR CENTER POSITION", "percent over 100");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GEAR LEFT POSITION", "percent over 100");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "GEAR RIGHT POSITION", "percent over 100");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "FLAPS HANDLE INDEX", "number");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "SPOILERS HANDLE POSITION", "percent");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "BRAKE PARKING POSITION", "Bool");
        SimConnect_AddToDataDefinition(hSimConnect, DEFINITION_PFD, "AUTOTHROTTLE ARMED", "Bool");

        SimConnect_RequestDataOnSimObject(hSimConnect, REQUEST_PFD, DEFINITION_PFD,
                                          SIMCONNECT_OBJECT_ID_USER, SIMCONNECT_PERIOD_VISUAL_FRAME);
        break;

    case SIMCONNECT_RECV_ID_SIMOBJECT_DATA: {
        SIMCONNECT_RECV_SIMOBJECT_DATA* pObjData = (SIMCONNECT_RECV_SIMOBJECT_DATA*)pData;
        if (pObjData->dwRequestID == REQUEST_PFD) {
            FlightData* p = (FlightData*)&pObjData->dwData;
            gFlightData = *p;

            ULONGLONG nowMs = GetTickCount64();
            if (gHavePrevSample) {
                double dt = (double)(nowMs - gPrevSampleTickMs) / 1000.0;
                if (dt > 0.005) {
                    gIasTrendKtPerSec = (gFlightData.airspeedKt - gPrevFlightData.airspeedKt) / dt;
                }
            }
            gPrevFlightData = gFlightData;
            gPrevSampleTickMs = nowMs;
            gHavePrevSample = true;

            if (gMainWindow != nullptr) {
                InvalidateRect(gMainWindow, nullptr, FALSE);
            }
            if (gNavWindow != nullptr) {
                InvalidateRect(gNavWindow, nullptr, FALSE);
            }
            if (gEcamWindow != nullptr) {
                InvalidateRect(gEcamWindow, nullptr, FALSE);
            }
        }
        break;
    }

    case SIMCONNECT_RECV_ID_QUIT:
        PostQuitMessage(0);
        break;

    default:
        break;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hwnd == gNavWindow) {
            NDRenderData ndData = {};
            ndData.headingDeg = gFlightData.headingDeg;
            ndData.selectedHeadingDeg = gFlightData.apHeadingBugDeg;
            ndData.groundSpeedKt = gFlightData.groundSpeedKt;
            ndData.trueAirspeedKt = gFlightData.trueAirspeedKt;
            PaintNavigationDisplay(hwnd, hdc, ndData, gSimConnected);
        } else if (hwnd == gEcamWindow) {
            ECAMRenderData ed = {};
            ed.n1Pct[0] = gFlightData.engN1Pct1;
            ed.n1Pct[1] = gFlightData.engN1Pct2;
            ed.n2Pct[0] = gFlightData.engN2Pct1;
            ed.n2Pct[1] = gFlightData.engN2Pct2;
            ed.egtC[0] = gFlightData.engEgtC1;
            ed.egtC[1] = gFlightData.engEgtC2;
            ed.fuelFlowPph[0] = gFlightData.fuelFlowPph1;
            ed.fuelFlowPph[1] = gFlightData.fuelFlowPph2;
            ed.oilPressPsi[0] = gFlightData.oilPressPsi1;
            ed.oilPressPsi[1] = gFlightData.oilPressPsi2;
            ed.oilTempC[0] = gFlightData.oilTempC1;
            ed.oilTempC[1] = gFlightData.oilTempC2;

            const double lbsToKg = 0.45359237;
            ed.fuelTotalKg = gFlightData.fuelTotalWeightLbs * lbsToKg;
            ed.fuelLeftKg = gFlightData.fuelTankLeftMainGal * gFlightData.fuelWeightPerGalLbs * lbsToKg;
            ed.fuelRightKg = gFlightData.fuelTankRightMainGal * gFlightData.fuelWeightPerGalLbs * lbsToKg;

            ed.hydPressurePsi[0] = gFlightData.hydPressure1Psi;
            ed.hydPressurePsi[1] = gFlightData.hydPressure2Psi;
            ed.hydQtyPct[0] = gFlightData.hydReservoirPct1;
            ed.hydQtyPct[1] = gFlightData.hydReservoirPct2;

            ed.mainBusVolts = gFlightData.mainBusVolts;
            ed.mainBusAmps = gFlightData.mainBusAmps;
            ed.genActive[0] = gFlightData.genActive1;
            ed.genActive[1] = gFlightData.genActive2;
            ed.batteryLoad = gFlightData.batteryLoad;

            ed.ambientTempC = gFlightData.ambientTempC;
            ed.cabinAltFt = gFlightData.cabinAltFt;
            ed.cabinVsFpm = gFlightData.cabinVsFpm;

            ed.gearNosePct = gFlightData.gearCenterPct;
            ed.gearLeftPct = gFlightData.gearLeftPct;
            ed.gearRightPct = gFlightData.gearRightPct;
            ed.flapHandle = gFlightData.flapHandleIndex;
            ed.spoilerHandlePct = gFlightData.spoilerHandlePct;
            ed.parkBrake = gFlightData.parkBrake;

            ed.ap1 = gFlightData.apMaster1;
            ed.ap2 = gFlightData.apMaster2;
            ed.fd = gFlightData.fdActive;
            ed.athr = gFlightData.athrArmed;
            ed.selectedAlt = gFlightData.apSelectedAltFt;
            ed.selectedHdg = gFlightData.apHeadingBugDeg;
            ed.selectedSpd = gFlightData.apSelectedKias;
            ed.selectedVs = gFlightData.apSelectedVsFpm;

            PaintECAMDisplay(hwnd, hdc, ed, gSimConnected, gEcamPage);
        } else {
            PaintPFD(hwnd, hdc);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_SIZE:
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;

    case WM_KEYDOWN:
        if (wParam >= '1' && wParam <= '7') {
            gEcamPage = (ECAMPage)(wParam - '1');
            if (gEcamWindow != nullptr) {
                InvalidateRect(gEcamWindow, nullptr, TRUE);
            }
            return 0;
        }
        if (wParam == 'Q' || wParam == VK_ESCAPE) {
            if (gMainWindow != nullptr) {
                DestroyWindow(gMainWindow);
            }
            if (gNavWindow != nullptr) {
                DestroyWindow(gNavWindow);
            }
            if (gEcamWindow != nullptr) {
                DestroyWindow(gEcamWindow);
            }
        }
        return 0;

    case WM_DESTROY:
        if (hwnd == gMainWindow) {
            gMainWindow = nullptr;
        }
        if (hwnd == gNavWindow) {
            gNavWindow = nullptr;
        }
        if (hwnd == gEcamWindow) {
            gEcamWindow = nullptr;
        }
        if (gMainWindow == nullptr && gNavWindow == nullptr && gEcamWindow == nullptr) {
            PostQuitMessage(0);
        }
        return 0;

    default:
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

int RunPFDApp() {
    HINSTANCE hInst = GetModuleHandle(nullptr);

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "FlightSimPFDWindow";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);

    if (!RegisterClassA(&wc)) {
        std::printf("Failed to register window class.\n");
        return 1;
    }

    gMainWindow = CreateWindowExA(
        0,
        "FlightSimPFDWindow",
        "MSFS PFD",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        1100, 820,
        nullptr,
        nullptr,
        hInst,
        nullptr
    );

    if (!gMainWindow) {
        std::printf("Failed to create main window.\n");
        return 1;
    }

    gNavWindow = CreateWindowExA(
        0,
        "FlightSimPFDWindow",
        "MSFS ND",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        780, 780,
        nullptr,
        nullptr,
        hInst,
        nullptr
    );

    if (!gNavWindow) {
        std::printf("Failed to create ND window.\n");
        DestroyWindow(gMainWindow);
        return 1;
    }

    gEcamWindow = CreateWindowExA(
        0,
        "FlightSimPFDWindow",
        "MSFS ECAM",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        620, 760,
        nullptr,
        nullptr,
        hInst,
        nullptr
    );

    if (!gEcamWindow) {
        std::printf("Failed to create ECAM window.\n");
        DestroyWindow(gNavWindow);
        DestroyWindow(gMainWindow);
        return 1;
    }

    ShowWindow(gMainWindow, SW_SHOW);
    UpdateWindow(gMainWindow);
    ShowWindow(gNavWindow, SW_SHOW);
    UpdateWindow(gNavWindow);
    ShowWindow(gEcamWindow, SW_SHOW);
    UpdateWindow(gEcamWindow);

    if (FAILED(SimConnect_Open(&hSimConnect, "PFD Window", nullptr, 0, 0, 0))) {
        std::printf("SimConnect_Open failed. Is MSFS running?\n");
    }

    MSG msg = {};
    bool running = true;

    while (running) {
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }

        if (hSimConnect != nullptr) {
            SimConnect_CallDispatch(hSimConnect, MyDispatchProc, nullptr);
        }

        Sleep(8);
    }

    if (hSimConnect != nullptr) {
        SimConnect_Close(hSimConnect);
        hSimConnect = nullptr;
    }

    return 0;
}
