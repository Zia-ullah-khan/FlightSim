#pragma once

#include <windows.h>

struct NDRenderData {
    double headingDeg;
    double selectedHeadingDeg;
    double groundSpeedKt;
    double trueAirspeedKt;
};

void PaintNavigationDisplay(HWND hwnd, HDC hdc, const NDRenderData& data, bool simConnected);
