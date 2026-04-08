#pragma once

#include <windows.h>

enum ECAMPage {
    ECAM_PAGE_ENG = 0,
    ECAM_PAGE_FUEL,
    ECAM_PAGE_HYD,
    ECAM_PAGE_ELEC,
    ECAM_PAGE_COND,
    ECAM_PAGE_WHEEL,
    ECAM_PAGE_STATUS,
    ECAM_PAGE_COUNT
};

struct ECAMRenderData {
    double n1Pct[2];
    double n2Pct[2];
    double egtC[2];
    double fuelFlowPph[2];
    double oilPressPsi[2];
    double oilTempC[2];

    double fuelTotalKg;
    double fuelLeftKg;
    double fuelRightKg;

    double hydPressurePsi[2];
    double hydQtyPct[2];

    double mainBusVolts;
    double mainBusAmps;
    double genActive[2];
    double batteryLoad;

    double ambientTempC;
    double cabinAltFt;
    double cabinVsFpm;

    double gearNosePct;
    double gearLeftPct;
    double gearRightPct;
    double flapHandle;
    double spoilerHandlePct;
    double parkBrake;

    double ap1;
    double ap2;
    double fd;
    double athr;
    double selectedAlt;
    double selectedHdg;
    double selectedSpd;
    double selectedVs;
};

void PaintECAMDisplay(HWND hwnd, HDC hdc, const ECAMRenderData& data, bool simConnected, ECAMPage page);
const char* GetECAMPageName(ECAMPage page);
