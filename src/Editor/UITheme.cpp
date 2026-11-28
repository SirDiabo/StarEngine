#include "UITheme.h"
#include "Core/LayoutSerializer.h"
#include "Core/EnvVar.h"
#include "Core/Widgets/WidgetFont.h"
#include <filesystem>
#include <unordered_map>
#include <cstdlib>
#include <cstdio>

static UIPalette MakeDarkPalette() {
    UIPalette p;
    p.windowBg = {24, 24, 27, 255};
    p.panelBg = {38, 38, 42, 255};
    p.panelBorder = {70, 70, 80, 255};

    p.tabBar = {35, 35, 38, 255};
    p.tabText = {200, 200, 200, 255};

    p.surfaceHover = {45, 45, 50, 255};
    p.surfaceSelected = {60, 80, 120, 255};

    p.splitter = {28, 28, 30, 255};
    p.splitterHover = {80, 120, 200, 255};

    p.dropZone = {60, 120, 220, 80};
    p.dropBorder = {80, 150, 255, 200};

    p.buttonBg = {48, 48, 54, 255};
    p.buttonHover = {60, 60, 68, 255};
    p.buttonPressed = {70, 100, 150, 255};
    p.buttonBorder = {80, 80, 90, 255};
    p.buttonText = {220, 220, 220, 255};
    p.buttonDisabledText = {110, 110, 115, 255};

    p.fieldBg = {38, 38, 42, 255};
    p.fieldBorder = {70, 70, 80, 255};

    p.textPrimary = {220, 220, 220, 255};
    p.textSecondary = {150, 150, 160, 255};
    p.sectionHeader = {180, 200, 230, 255};

    p.accent = {100, 160, 230, 255};
    p.danger = {190, 70, 70, 255};
    p.dangerBg = {160, 55, 55, 255};
    p.success = {40, 160, 75, 255};
    p.successBg = {30, 130, 60, 255};
    return p;
}

static UIPalette MakeLightPalette() {
    UIPalette p;
    p.windowBg = {245, 245, 247, 255};
    p.panelBg = {255, 255, 255, 255};
    p.panelBorder = {210, 210, 215, 255};

    p.tabBar = {230, 230, 233, 255};
    p.tabText = {40, 40, 44, 255};

    p.surfaceHover = {225, 225, 230, 255};
    p.surfaceSelected = {190, 215, 245, 255};

    p.splitter = {215, 215, 219, 255};
    p.splitterHover = {80, 120, 200, 255};

    p.dropZone = {60, 120, 220, 60};
    p.dropBorder = {60, 120, 220, 200};

    p.buttonBg = {240, 240, 242, 255};
    p.buttonHover = {225, 225, 230, 255};
    p.buttonPressed = {190, 215, 245, 255};
    p.buttonBorder = {200, 200, 205, 255};
    p.buttonText = {35, 35, 38, 255};
    p.buttonDisabledText = {170, 170, 175, 255};

    p.fieldBg = {252, 252, 253, 255};
    p.fieldBorder = {205, 205, 210, 255};

    p.textPrimary = {30, 30, 34, 255};
    p.textSecondary = {110, 110, 120, 255};
    p.sectionHeader = {40, 90, 165, 255};

    p.accent = {50, 110, 200, 255};
    p.danger = {195, 70, 70, 255};
    p.dangerBg = {175, 60, 60, 255};
    p.success = {50, 140, 80, 255};
    p.successBg = {40, 120, 65, 255};
    return p;
}

static UIPalette MakeMidnightPalette() {
    UIPalette p;
    p.windowBg = {14, 16, 26, 255};
    p.panelBg = {24, 27, 40, 255};
    p.panelBorder = {50, 55, 78, 255};

    p.tabBar = {20, 23, 35, 255};
    p.tabText = {195, 200, 220, 255};

    p.surfaceHover = {34, 38, 55, 255};
    p.surfaceSelected = {50, 55, 100, 255};

    p.splitter = {16, 18, 28, 255};
    p.splitterHover = {90, 100, 200, 255};

    p.dropZone = {70, 90, 220, 80};
    p.dropBorder = {100, 120, 240, 200};

    p.buttonBg = {32, 35, 52, 255};
    p.buttonHover = {42, 46, 66, 255};
    p.buttonPressed = {70, 75, 130, 255};
    p.buttonBorder = {60, 65, 90, 255};
    p.buttonText = {220, 222, 235, 255};
    p.buttonDisabledText = {100, 103, 125, 255};

    p.fieldBg = {22, 25, 38, 255};
    p.fieldBorder = {50, 55, 78, 255};

    p.textPrimary = {220, 222, 235, 255};
    p.textSecondary = {140, 145, 175, 255};
    p.sectionHeader = {160, 175, 230, 255};

    p.accent = {110, 130, 240, 255};
    p.danger = {200, 75, 90, 255};
    p.dangerBg = {165, 58, 72, 255};
    p.success = {60, 170, 130, 255};
    p.successBg = {45, 135, 102, 255};
    return p;
}

static UIPalette MakeSlatePalette() {
    UIPalette p;
    p.windowBg = {22, 24, 27, 255};
    p.panelBg = {34, 37, 41, 255};
    p.panelBorder = {60, 65, 71, 255};

    p.tabBar = {30, 33, 37, 255};
    p.tabText = {195, 200, 205, 255};

    p.surfaceHover = {42, 46, 51, 255};
    p.surfaceSelected = {45, 75, 85, 255};

    p.splitter = {25, 27, 30, 255};
    p.splitterHover = {70, 150, 165, 255};

    p.dropZone = {60, 160, 180, 80};
    p.dropBorder = {80, 190, 210, 200};

    p.buttonBg = {42, 46, 51, 255};
    p.buttonHover = {54, 59, 65, 255};
    p.buttonPressed = {55, 100, 110, 255};
    p.buttonBorder = {72, 78, 85, 255};
    p.buttonText = {215, 218, 220, 255};
    p.buttonDisabledText = {105, 108, 112, 255};

    p.fieldBg = {34, 37, 41, 255};
    p.fieldBorder = {60, 65, 71, 255};

    p.textPrimary = {215, 218, 220, 255};
    p.textSecondary = {145, 150, 155, 255};
    p.sectionHeader = {150, 200, 210, 255};

    p.accent = {70, 180, 195, 255};
    p.danger = {195, 75, 75, 255};
    p.dangerBg = {162, 58, 58, 255};
    p.success = {60, 170, 120, 255};
    p.successBg = {45, 135, 95, 255};
    return p;
}

static UIPalette MakeForestPalette() {
    UIPalette p;
    p.windowBg = {18, 22, 18, 255};
    p.panelBg = {28, 34, 28, 255};
    p.panelBorder = {55, 65, 52, 255};

    p.tabBar = {24, 29, 24, 255};
    p.tabText = {200, 205, 195, 255};

    p.surfaceHover = {36, 44, 36, 255};
    p.surfaceSelected = {55, 80, 50, 255};

    p.splitter = {20, 24, 20, 255};
    p.splitterHover = {110, 170, 90, 255};

    p.dropZone = {90, 170, 80, 80};
    p.dropBorder = {120, 200, 100, 200};

    p.buttonBg = {38, 45, 37, 255};
    p.buttonHover = {48, 57, 46, 255};
    p.buttonPressed = {70, 110, 62, 255};
    p.buttonBorder = {65, 75, 60, 255};
    p.buttonText = {220, 224, 215, 255};
    p.buttonDisabledText = {105, 110, 100, 255};

    p.fieldBg = {28, 34, 28, 255};
    p.fieldBorder = {55, 65, 52, 255};

    p.textPrimary = {220, 224, 215, 255};
    p.textSecondary = {150, 158, 145, 255};
    p.sectionHeader = {170, 210, 140, 255};

    p.accent = {120, 190, 95, 255};
    p.danger = {200, 90, 70, 255};
    p.dangerBg = {165, 68, 52, 255};
    p.success = {90, 180, 90, 255};
    p.successBg = {65, 145, 68, 255};
    return p;
}

static UIPalette MakeSandPalette() {
    UIPalette p;
    p.windowBg = {245, 238, 225, 255};
    p.panelBg = {250, 245, 235, 255};
    p.panelBorder = {220, 205, 185, 255};

    p.tabBar = {235, 225, 208, 255};
    p.tabText = {60, 50, 38, 255};

    p.surfaceHover = {232, 220, 200, 255};
    p.surfaceSelected = {235, 195, 160, 255};

    p.splitter = {222, 208, 188, 255};
    p.splitterHover = {210, 130, 80, 255};

    p.dropZone = {210, 130, 80, 60};
    p.dropBorder = {200, 110, 60, 200};

    p.buttonBg = {242, 234, 220, 255};
    p.buttonHover = {230, 218, 198, 255};
    p.buttonPressed = {225, 180, 145, 255};
    p.buttonBorder = {205, 190, 168, 255};
    p.buttonText = {55, 45, 34, 255};
    p.buttonDisabledText = {160, 148, 130, 255};

    p.fieldBg = {252, 248, 240, 255};
    p.fieldBorder = {212, 197, 175, 255};

    p.textPrimary = {50, 42, 32, 255};
    p.textSecondary = {120, 105, 88, 255};
    p.sectionHeader = {175, 95, 45, 255};

    p.accent = {195, 105, 50, 255};
    p.danger = {190, 75, 60, 255};
    p.dangerBg = {172, 65, 52, 255};
    p.success = {90, 135, 65, 255};
    p.successBg = {75, 118, 55, 255};
    return p;
}

static UIPalette MakeMatchaLattePalette() {
    UIPalette p;
    p.windowBg = {244, 246, 232, 255};
    p.panelBg = {250, 251, 240, 255};
    p.panelBorder = {205, 212, 175, 255};

    p.tabBar = {228, 233, 200, 255};
    p.tabText = {55, 65, 35, 255};

    p.surfaceHover = {225, 232, 195, 255};
    p.surfaceSelected = {195, 215, 140, 255};

    p.splitter = {210, 218, 180, 255};
    p.splitterHover = {130, 175, 70, 255};

    p.dropZone = {130, 175, 70, 60};
    p.dropBorder = {110, 160, 55, 200};

    p.buttonBg = {238, 242, 215, 255};
    p.buttonHover = {222, 230, 185, 255};
    p.buttonPressed = {190, 212, 130, 255};
    p.buttonBorder = {195, 205, 160, 255};
    p.buttonText = {50, 60, 30, 255};
    p.buttonDisabledText = {150, 158, 120, 255};

    p.fieldBg = {250, 251, 240, 255};
    p.fieldBorder = {200, 208, 168, 255};

    p.textPrimary = {45, 55, 28, 255};
    p.textSecondary = {110, 120, 78, 255};
    p.sectionHeader = {95, 135, 45, 255};

    p.accent = {120, 165, 55, 255};
    p.danger = {195, 75, 65, 255};
    p.dangerBg = {178, 65, 55, 255};
    p.success = {85, 150, 60, 255};
    p.successBg = {68, 130, 48, 255};
    return p;
}

static UIPalette MakeSunsetPalette() {
    UIPalette p;
    p.windowBg = {22, 20, 19, 255};
    p.panelBg = {34, 31, 29, 255};
    p.panelBorder = {65, 58, 52, 255};

    p.tabBar = {30, 27, 25, 255};
    p.tabText = {215, 205, 195, 255};

    p.surfaceHover = {44, 40, 37, 255};
    p.surfaceSelected = {95, 65, 40, 255};

    p.splitter = {26, 23, 21, 255};
    p.splitterHover = {230, 140, 60, 255};

    p.dropZone = {230, 140, 60, 80};
    p.dropBorder = {245, 165, 90, 200};

    p.buttonBg = {44, 40, 37, 255};
    p.buttonHover = {56, 50, 45, 255};
    p.buttonPressed = {150, 95, 50, 255};
    p.buttonBorder = {75, 66, 58, 255};
    p.buttonText = {225, 216, 208, 255};
    p.buttonDisabledText = {110, 102, 95, 255};

    p.fieldBg = {34, 31, 29, 255};
    p.fieldBorder = {65, 58, 52, 255};

    p.textPrimary = {225, 216, 208, 255};
    p.textSecondary = {155, 143, 132, 255};
    p.sectionHeader = {235, 155, 90, 255};

    p.accent = {230, 140, 60, 255};
    p.danger = {205, 75, 65, 255};
    p.dangerBg = {170, 62, 55, 255};
    p.success = {130, 175, 80, 255};
    p.successBg = {100, 145, 62, 255};
    return p;
}

static UIPalette MakeHoneyPalette() {
    UIPalette p;
    p.windowBg = {250, 244, 225, 255};
    p.panelBg = {255, 250, 235, 255};
    p.panelBorder = {225, 205, 155, 255};

    p.tabBar = {240, 225, 180, 255};
    p.tabText = {70, 55, 20, 255};

    p.surfaceHover = {235, 218, 165, 255};
    p.surfaceSelected = {240, 195, 100, 255};

    p.splitter = {228, 210, 165, 255};
    p.splitterHover = {220, 150, 40, 255};

    p.dropZone = {220, 150, 40, 60};
    p.dropBorder = {200, 130, 20, 200};

    p.buttonBg = {246, 236, 205, 255};
    p.buttonHover = {235, 218, 175, 255};
    p.buttonPressed = {230, 175, 90, 255};
    p.buttonBorder = {210, 190, 140, 255};
    p.buttonText = {60, 48, 18, 255};
    p.buttonDisabledText = {165, 150, 110, 255};

    p.fieldBg = {253, 248, 232, 255};
    p.fieldBorder = {215, 197, 148, 255};

    p.textPrimary = {55, 43, 15, 255};
    p.textSecondary = {130, 112, 68, 255};
    p.sectionHeader = {180, 120, 20, 255};

    p.accent = {225, 155, 30, 255};
    p.danger = {195, 75, 65, 255};
    p.dangerBg = {178, 65, 55, 255};
    p.success = {95, 140, 60, 255};
    p.successBg = {78, 122, 50, 255};
    return p;
}

static UIPalette MakeLavenderPalette() {
    UIPalette p;
    p.windowBg = {242, 238, 248, 255};
    p.panelBg = {249, 246, 253, 255};
    p.panelBorder = {205, 195, 225, 255};

    p.tabBar = {225, 215, 240, 255};
    p.tabText = {55, 45, 75, 255};

    p.surfaceHover = {220, 208, 238, 255};
    p.surfaceSelected = {195, 170, 225, 255};

    p.splitter = {212, 202, 232, 255};
    p.splitterHover = {150, 100, 210, 255};

    p.dropZone = {150, 100, 210, 60};
    p.dropBorder = {130, 80, 195, 200};

    p.buttonBg = {238, 232, 248, 255};
    p.buttonHover = {222, 212, 240, 255};
    p.buttonPressed = {190, 160, 220, 255};
    p.buttonBorder = {200, 188, 222, 255};
    p.buttonText = {50, 42, 70, 255};
    p.buttonDisabledText = {150, 142, 168, 255};

    p.fieldBg = {250, 247, 253, 255};
    p.fieldBorder = {202, 192, 224, 255};

    p.textPrimary = {45, 38, 65, 255};
    p.textSecondary = {112, 100, 138, 255};
    p.sectionHeader = {130, 75, 195, 255};

    p.accent = {150, 100, 215, 255};
    p.danger = {195, 75, 75, 255};
    p.dangerBg = {178, 65, 65, 255};
    p.success = {80, 150, 100, 255};
    p.successBg = {65, 130, 82, 255};
    return p;
}

static UIPalette MakeMintPalette() {
    UIPalette p;
    p.windowBg = {238, 248, 240, 255};
    p.panelBg = {246, 253, 248, 255};
    p.panelBorder = {180, 220, 190, 255};

    p.tabBar = {210, 238, 215, 255};
    p.tabText = {30, 65, 42, 255};

    p.surfaceHover = {200, 232, 205, 255};
    p.surfaceSelected = {150, 220, 165, 255};

    p.splitter = {195, 228, 200, 255};
    p.splitterHover = {60, 195, 120, 255};

    p.dropZone = {60, 195, 120, 60};
    p.dropBorder = {40, 175, 100, 200};

    p.buttonBg = {232, 248, 235, 255};
    p.buttonHover = {208, 235, 212, 255};
    p.buttonPressed = {130, 210, 155, 255};
    p.buttonBorder = {185, 220, 190, 255};
    p.buttonText = {25, 58, 38, 255};
    p.buttonDisabledText = {140, 165, 148, 255};

    p.fieldBg = {248, 253, 249, 255};
    p.fieldBorder = {188, 222, 195, 255};

    p.textPrimary = {22, 55, 35, 255};
    p.textSecondary = {90, 128, 100, 255};
    p.sectionHeader = {30, 145, 85, 255};

    p.accent = {50, 180, 110, 255};
    p.danger = {195, 75, 65, 255};
    p.dangerBg = {178, 65, 55, 255};
    p.success = {45, 165, 95, 255};
    p.successBg = {35, 145, 80, 255};
    return p;
}

static UIPalette MakeCottonCandyPalette() {
    UIPalette p;
    p.windowBg = {252, 240, 245, 255};
    p.panelBg = {255, 248, 250, 255};
    p.panelBorder = {235, 195, 210, 255};

    p.tabBar = {248, 220, 232, 255};
    p.tabText = {75, 35, 50, 255};

    p.surfaceHover = {245, 210, 225, 255};
    p.surfaceSelected = {250, 165, 195, 255};

    p.splitter = {238, 212, 224, 255};
    p.splitterHover = {235, 100, 155, 255};

    p.dropZone = {235, 100, 155, 60};
    p.dropBorder = {220, 75, 135, 200};

    p.buttonBg = {252, 232, 240, 255};
    p.buttonHover = {247, 215, 228, 255};
    p.buttonPressed = {245, 155, 185, 255};
    p.buttonBorder = {230, 200, 213, 255};
    p.buttonText = {70, 32, 45, 255};
    p.buttonDisabledText = {175, 145, 155, 255};

    p.fieldBg = {254, 245, 248, 255};
    p.fieldBorder = {233, 200, 213, 255};

    p.textPrimary = {65, 28, 40, 255};
    p.textSecondary = {140, 100, 115, 255};
    p.sectionHeader = {200, 55, 115, 255};

    p.accent = {235, 105, 160, 255};
    p.danger = {200, 70, 70, 255};
    p.dangerBg = {182, 60, 60, 255};
    p.success = {85, 150, 95, 255};
    p.successBg = {68, 130, 78, 255};
    return p;
}

static UIPalette MakePlumPalette() {
    UIPalette p;
    p.windowBg = {24, 16, 24, 255};
    p.panelBg = {38, 27, 38, 255};
    p.panelBorder = {70, 52, 70, 255};

    p.tabBar = {32, 22, 32, 255};
    p.tabText = {215, 200, 215, 255};

    p.surfaceHover = {50, 37, 50, 255};
    p.surfaceSelected = {95, 55, 95, 255};

    p.splitter = {26, 18, 26, 255};
    p.splitterHover = {200, 90, 190, 255};

    p.dropZone = {200, 90, 190, 80};
    p.dropBorder = {225, 115, 215, 200};

    p.buttonBg = {46, 33, 46, 255};
    p.buttonHover = {58, 43, 58, 255};
    p.buttonPressed = {120, 65, 118, 255};
    p.buttonBorder = {78, 60, 78, 255};
    p.buttonText = {228, 216, 228, 255};
    p.buttonDisabledText = {115, 100, 115, 255};

    p.fieldBg = {36, 26, 36, 255};
    p.fieldBorder = {70, 52, 70, 255};

    p.textPrimary = {228, 216, 228, 255};
    p.textSecondary = {162, 142, 162, 255};
    p.sectionHeader = {225, 140, 215, 255};

    p.accent = {195, 90, 190, 255};
    p.danger = {210, 78, 88, 255};
    p.dangerBg = {172, 62, 70, 255};
    p.success = {90, 170, 120, 255};
    p.successBg = {68, 138, 95, 255};
    return p;
}

static UIPalette MakeHighContrastPalette() {
    UIPalette p;
    p.windowBg = {0, 0, 0, 255};
    p.panelBg = {8, 8, 8, 255};
    p.panelBorder = {190, 190, 190, 255};

    p.tabBar = {7, 7, 7, 255};
    p.tabText = {225, 225, 225, 255};

    p.surfaceHover = {40, 40, 40, 255};
    p.surfaceSelected = {90, 78, 0, 255};

    p.splitter = {3, 3, 3, 255};
    p.splitterHover = {255, 221, 0, 255};

    p.dropZone = {255, 221, 0, 80};
    p.dropBorder = {255, 221, 0, 200};

    p.buttonBg = {23, 23, 23, 255};
    p.buttonHover = {38, 38, 38, 255};
    p.buttonPressed = {130, 112, 0, 255};
    p.buttonBorder = {230, 230, 230, 255};
    p.buttonText = {255, 255, 255, 255};
    p.buttonDisabledText = {140, 140, 140, 255};

    p.fieldBg = {8, 8, 8, 255};
    p.fieldBorder = {230, 230, 230, 255};

    p.textPrimary = {255, 255, 255, 255};
    p.textSecondary = {205, 205, 205, 255};
    p.sectionHeader = {255, 235, 110, 255};

    p.accent = {255, 221, 0, 255};
    p.danger = {255, 95, 95, 255};
    p.dangerBg = {190, 50, 50, 255};
    p.success = {70, 225, 110, 255};
    p.successBg = {30, 150, 70, 255};
    return p;
}

static UIPalette MakeTerminalPalette() {
    UIPalette p;
    p.windowBg = {0, 0, 0, 255};
    p.panelBg = {5, 9, 5, 255};
    p.panelBorder = {30, 70, 35, 255};

    p.tabBar = {4, 7, 4, 255};
    p.tabText = {133, 212, 141, 255};

    p.surfaceHover = {12, 30, 14, 255};
    p.surfaceSelected = {16, 66, 24, 255};

    p.splitter = {2, 4, 2, 255};
    p.splitterHover = {60, 255, 100, 255};

    p.dropZone = {60, 255, 100, 80};
    p.dropBorder = {60, 255, 100, 200};

    p.buttonBg = {20, 24, 20, 255};
    p.buttonHover = {35, 39, 35, 255};
    p.buttonPressed = {24, 96, 36, 255};
    p.buttonBorder = {65, 68, 65, 255};
    p.buttonText = {150, 240, 160, 255};
    p.buttonDisabledText = {69, 106, 73, 255};

    p.fieldBg = {5, 9, 5, 255};
    p.fieldBorder = {30, 70, 35, 255};

    p.textPrimary = {150, 240, 160, 255};
    p.textSecondary = {70, 160, 85, 255};
    p.sectionHeader = {130, 255, 150, 255};

    p.accent = {60, 255, 100, 255};
    p.danger = {235, 75, 60, 255};
    p.dangerBg = {170, 50, 40, 255};
    p.success = {60, 230, 90, 255};
    p.successBg = {30, 150, 55, 255};
    return p;
}

static UIPalette MakeEmberPalette() {
    UIPalette p;
    p.windowBg = {14, 7, 11, 255};
    p.panelBg = {36, 19, 25, 255};
    p.panelBorder = {86, 48, 60, 255};

    p.tabBar = {30, 16, 20, 255};
    p.tabText = {214, 199, 204, 255};

    p.surfaceHover = {52, 28, 36, 255};
    p.surfaceSelected = {98, 30, 48, 255};

    p.splitter = {23, 12, 17, 255};
    p.splitterHover = {240, 62, 88, 255};

    p.dropZone = {240, 62, 88, 80};
    p.dropBorder = {240, 62, 88, 200};

    p.buttonBg = {49, 33, 39, 255};
    p.buttonHover = {62, 47, 53, 255};
    p.buttonPressed = {134, 38, 62, 255};
    p.buttonBorder = {89, 76, 80, 255};
    p.buttonText = {238, 224, 228, 255};
    p.buttonDisabledText = {121, 106, 111, 255};

    p.fieldBg = {36, 19, 25, 255};
    p.fieldBorder = {86, 48, 60, 255};

    p.textPrimary = {238, 224, 228, 255};
    p.textSecondary = {176, 142, 152, 255};
    p.sectionHeader = {250, 150, 168, 255};

    p.accent = {240, 62, 88, 255};
    p.danger = {190, 70, 70, 255};
    p.dangerBg = {162, 60, 60, 255};
    p.success = {40, 160, 75, 255};
    p.successBg = {34, 136, 64, 255};
    return p;
}

static UIPalette MakeCyberPalette() {
    UIPalette p;
    p.windowBg = {5, 7, 16, 255};
    p.panelBg = {13, 16, 30, 255};
    p.panelBorder = {40, 52, 92, 255};

    p.tabBar = {11, 13, 25, 255};
    p.tabText = {190, 210, 228, 255};

    p.surfaceHover = {24, 28, 52, 255};
    p.surfaceSelected = {66, 26, 84, 255};

    p.splitter = {8, 11, 22, 255};
    p.splitterHover = {255, 60, 200, 255};

    p.dropZone = {0, 232, 255, 80};
    p.dropBorder = {0, 232, 255, 200};

    p.buttonBg = {28, 30, 44, 255};
    p.buttonHover = {42, 45, 57, 255};
    p.buttonPressed = {96, 34, 120, 255};
    p.buttonBorder = {71, 73, 84, 255};
    p.buttonText = {214, 236, 255, 255};
    p.buttonDisabledText = {99, 108, 124, 255};

    p.fieldBg = {13, 16, 30, 255};
    p.fieldBorder = {40, 52, 92, 255};

    p.textPrimary = {214, 236, 255, 255};
    p.textSecondary = {124, 154, 190, 255};
    p.sectionHeader = {255, 100, 215, 255};

    p.accent = {0, 232, 255, 255};
    p.danger = {190, 70, 70, 255};
    p.dangerBg = {162, 60, 60, 255};
    p.success = {30, 215, 140, 255};
    p.successBg = {18, 150, 100, 255};
    return p;
}

static UIPalette MakeVaporwavePalette() {
    UIPalette p;
    p.windowBg = {24, 10, 42, 255};
    p.panelBg = {40, 20, 64, 255};
    p.panelBorder = {88, 56, 128, 255};

    p.tabBar = {33, 16, 52, 255};
    p.tabText = {221, 203, 232, 255};

    p.surfaceHover = {56, 30, 86, 255};
    p.surfaceSelected = {92, 44, 128, 255};

    p.splitter = {30, 14, 51, 255};
    p.splitterHover = {255, 113, 206, 255};

    p.dropZone = {255, 113, 206, 80};
    p.dropBorder = {255, 113, 206, 200};

    p.buttonBg = {53, 34, 75, 255};
    p.buttonHover = {66, 48, 87, 255};
    p.buttonPressed = {128, 60, 150, 255};
    p.buttonBorder = {92, 76, 110, 255};
    p.buttonText = {246, 228, 255, 255};
    p.buttonDisabledText = {126, 108, 143, 255};

    p.fieldBg = {40, 20, 64, 255};
    p.fieldBorder = {88, 56, 128, 255};

    p.textPrimary = {246, 228, 255, 255};
    p.textSecondary = {178, 148, 208, 255};
    p.sectionHeader = {1, 205, 254, 255};

    p.accent = {255, 113, 206, 255};
    p.danger = {190, 70, 70, 255};
    p.dangerBg = {162, 60, 60, 255};
    p.success = {5, 220, 170, 255};
    p.successBg = {5, 160, 125, 255};
    return p;
}

static UIPalette MakeFrutigerAeroPalette() {
    UIPalette p;
    p.windowBg = {206, 232, 246, 255};
    p.panelBg = {238, 248, 255, 255};
    p.panelBorder = {150, 196, 220, 255};

    p.tabBar = {190, 222, 240, 255};
    p.tabText = {8, 34, 62, 255};

    p.surfaceHover = {214, 238, 250, 255};
    p.surfaceSelected = {168, 224, 242, 255};

    p.splitter = {217, 226, 232, 255};
    p.splitterHover = {0, 138, 176, 255};

    p.dropZone = {0, 138, 176, 60};
    p.dropBorder = {0, 138, 176, 200};

    p.buttonBg = {222, 241, 252, 255};
    p.buttonHover = {202, 231, 248, 255};
    p.buttonPressed = {120, 205, 232, 255};
    p.buttonBorder = {140, 190, 216, 255};
    p.buttonText = {14, 46, 78, 255};
    p.buttonDisabledText = {143, 167, 186, 255};

    p.fieldBg = {250, 253, 255, 255};
    p.fieldBorder = {150, 196, 220, 255};

    p.textPrimary = {14, 46, 78, 255};
    p.textSecondary = {70, 108, 134, 255};
    p.sectionHeader = {0, 92, 130, 255};

    p.accent = {0, 138, 176, 255};
    p.danger = {195, 70, 70, 255};
    p.dangerBg = {166, 60, 60, 255};
    p.success = {30, 150, 100, 255};
    p.successBg = {20, 125, 80, 255};
    return p;
}

static UIPalette MakeDarkAcademiaPalette() {
    UIPalette p;
    p.windowBg = {27, 20, 14, 255};
    p.panelBg = {50, 38, 27, 255};
    p.panelBorder = {92, 74, 52, 255};

    p.tabBar = {41, 31, 22, 255};
    p.tabText = {210, 198, 176, 255};

    p.surfaceHover = {62, 48, 34, 255};
    p.surfaceSelected = {92, 66, 34, 255};

    p.splitter = {36, 27, 19, 255};
    p.splitterHover = {206, 166, 80, 255};

    p.dropZone = {206, 166, 80, 80};
    p.dropBorder = {206, 166, 80, 200};

    p.buttonBg = {62, 51, 41, 255};
    p.buttonHover = {75, 64, 54, 255};
    p.buttonPressed = {124, 90, 42, 255};
    p.buttonBorder = {99, 90, 82, 255};
    p.buttonText = {232, 220, 196, 255};
    p.buttonDisabledText = {127, 115, 100, 255};

    p.fieldBg = {50, 38, 27, 255};
    p.fieldBorder = {92, 74, 52, 255};

    p.textPrimary = {232, 220, 196, 255};
    p.textSecondary = {176, 156, 126, 255};
    p.sectionHeader = {226, 196, 120, 255};

    p.accent = {206, 166, 80, 255};
    p.danger = {176, 56, 62, 255};
    p.dangerBg = {140, 42, 48, 255};
    p.success = {100, 150, 80, 255};
    p.successBg = {78, 120, 60, 255};
    return p;
}

static UIPalette MakePaperPalette() {
    UIPalette p;
    p.windowBg = {236, 234, 228, 255};
    p.panelBg = {250, 249, 245, 255};
    p.panelBorder = {200, 198, 190, 255};

    p.tabBar = {235, 234, 230, 255};
    p.tabText = {53, 53, 54, 255};

    p.surfaceHover = {238, 238, 233, 255};
    p.surfaceSelected = {214, 213, 206, 255};

    p.splitter = {228, 227, 223, 255};
    p.splitterHover = {62, 62, 68, 255};

    p.dropZone = {62, 62, 68, 60};
    p.dropBorder = {62, 62, 68, 200};

    p.buttonBg = {240, 239, 234, 255};
    p.buttonHover = {228, 227, 221, 255};
    p.buttonPressed = {190, 189, 181, 255};
    p.buttonBorder = {195, 194, 191, 255};
    p.buttonText = {26, 26, 28, 255};
    p.buttonDisabledText = {159, 158, 156, 255};

    p.fieldBg = {255, 255, 253, 255};
    p.fieldBorder = {200, 198, 190, 255};

    p.textPrimary = {26, 26, 28, 255};
    p.textSecondary = {98, 98, 104, 255};
    p.sectionHeader = {20, 20, 22, 255};

    p.accent = {62, 62, 68, 255};
    p.danger = {195, 70, 70, 255};
    p.dangerBg = {166, 60, 60, 255};
    p.success = {50, 140, 80, 255};
    p.successBg = {42, 119, 68, 255};
    return p;
}

struct ThemePreset {
    const char* name;
    UIPalette (*make)();
};

static const ThemePreset kPresets[] = {
    {"Dark", MakeDarkPalette},
    {"Light", MakeLightPalette},
    {"Midnight", MakeMidnightPalette},
    {"Slate", MakeSlatePalette},
    {"Forest", MakeForestPalette},
    {"Sand", MakeSandPalette},
    {"Matcha Latte", MakeMatchaLattePalette},
    {"Sunset", MakeSunsetPalette},
    {"Honey", MakeHoneyPalette},
    {"Lavender", MakeLavenderPalette},
    {"Mint", MakeMintPalette},
    {"Cotton Candy", MakeCottonCandyPalette},
    {"Plum", MakePlumPalette},
    {"High Contrast", MakeHighContrastPalette},
    {"Terminal", MakeTerminalPalette},
    {"Ember", MakeEmberPalette},
    {"Cyber", MakeCyberPalette},
    {"Vaporwave", MakeVaporwavePalette},
    {"Frutiger Aero", MakeFrutigerAeroPalette},
    {"Dark Academia", MakeDarkAcademiaPalette},
    {"Paper", MakePaperPalette},
};
static const int kPresetCount = sizeof(kPresets) / sizeof(kPresets[0]);

static const UIColorFieldInfo kFields[] = {
    {"Window Background",      &UIPalette::windowBg},
    {"Panel Background",       &UIPalette::panelBg},
    {"Panel Border",           &UIPalette::panelBorder},
    {"Tab Bar",                &UIPalette::tabBar},
    {"Tab Text",               &UIPalette::tabText},
    {"Hover Surface",          &UIPalette::surfaceHover},
    {"Selected Surface",       &UIPalette::surfaceSelected},
    {"Splitter",               &UIPalette::splitter},
    {"Splitter (Hover)",       &UIPalette::splitterHover},
    {"Drop Zone",              &UIPalette::dropZone},
    {"Drop Zone Border",       &UIPalette::dropBorder},
    {"Button",                 &UIPalette::buttonBg},
    {"Button (Hover)",         &UIPalette::buttonHover},
    {"Button (Pressed)",       &UIPalette::buttonPressed},
    {"Button Border",          &UIPalette::buttonBorder},
    {"Button Text",            &UIPalette::buttonText},
    {"Button Text (Disabled)", &UIPalette::buttonDisabledText},
    {"Field Background",       &UIPalette::fieldBg},
    {"Field Border",           &UIPalette::fieldBorder},
    {"Primary Text",           &UIPalette::textPrimary},
    {"Secondary Text",         &UIPalette::textSecondary},
    {"Section Header",         &UIPalette::sectionHeader},
    {"Accent",                 &UIPalette::accent},
    {"Danger (Hover)",         &UIPalette::danger},
    {"Danger",                 &UIPalette::dangerBg},
    {"Success (Hover)",        &UIPalette::success},
    {"Success",                &UIPalette::successBg},
};
static const int kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

static int g_presetIndex = 0;
static UIPalette g_basePalette = MakeDarkPalette();
static UIPalette g_effectivePalette = MakeDarkPalette();

static unsigned g_version = 0;
static bool g_hasOverride[kFieldCount] = {};
static Color g_overrideValue[kFieldCount] = {};

static void RecomputeEffectivePalette() {
    g_version++;
    g_effectivePalette = g_basePalette;
    for (int i = 0; i < kFieldCount; i++) {
        if (g_hasOverride[i]) g_effectivePalette.*(kFields[i].member) = g_overrideValue[i];
    }
}

static std::string GetThemeConfigPath() {
    std::string home;
#ifdef _WIN32
    home = GetEnvironmentValue("USERPROFILE");
    if (home.empty()) home = ".";
#else
    const char* h = getenv("HOME");
    home = h ? h : ".";
#endif
    std::filesystem::path dir = std::filesystem::path(home) / ".starengine";
    std::filesystem::create_directories(dir);
    return (dir / "theme.cfg").string();
}

namespace UITheme {

const UIPalette& Get() {
    return g_effectivePalette;
}

unsigned Version() {
    return g_version;
}

Font GetFont() {
    return WidgetFont::Get();
}

int PresetCount() {
    return kPresetCount;
}

const char* PresetName(int index) {
    if (index < 0 || index >= kPresetCount) return "";
    return kPresets[index].name;
}

int GetPresetIndex() {
    return g_presetIndex;
}

void SetPreset(int index) {
    if (index < 0 || index >= kPresetCount) return;
    g_presetIndex = index;
    g_basePalette = kPresets[index].make();
    ClearAllOverrides();
}

int FieldCount() {
    return kFieldCount;
}

const UIColorFieldInfo& Field(int index) {
    return kFields[index];
}

void SetOverride(int fieldIndex, Color value) {
    if (fieldIndex < 0 || fieldIndex >= kFieldCount) return;
    g_hasOverride[fieldIndex] = true;
    g_overrideValue[fieldIndex] = value;
    RecomputeEffectivePalette();
}

void ClearOverride(int fieldIndex) {
    if (fieldIndex < 0 || fieldIndex >= kFieldCount) return;
    g_hasOverride[fieldIndex] = false;
    RecomputeEffectivePalette();
}

void ClearAllOverrides() {
    for (int i = 0; i < kFieldCount; i++) g_hasOverride[i] = false;
    RecomputeEffectivePalette();
}

bool HasOverride(int fieldIndex) {
    if (fieldIndex < 0 || fieldIndex >= kFieldCount) return false;
    return g_hasOverride[fieldIndex];
}

void Save() {
    std::unordered_map<std::string, std::string> data;
    data["preset"] = g_presetIndex >= 0 ? kPresets[g_presetIndex].name : "Custom";
    for (int i = 0; i < kFieldCount; i++) {
        Color c = g_basePalette.*(kFields[i].member);
        char hex[9];
        snprintf(hex, sizeof(hex), "%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
        data[std::string("base:") + kFields[i].name] = hex;
    }
    for (int i = 0; i < kFieldCount; i++) {
        if (!g_hasOverride[i]) continue;
        Color c = g_overrideValue[i];
        char hex[9];
        snprintf(hex, sizeof(hex), "%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
        data[std::string("override:") + kFields[i].name] = hex;
    }
    LayoutSerializer::Save(GetThemeConfigPath(), data);
}

void Load() {
    std::unordered_map<std::string, std::string> data;
    if (!LayoutSerializer::Load(GetThemeConfigPath(), data)) return;

    auto readBase = [&](UIPalette& out) {
        bool any = false;
        for (int i = 0; i < kFieldCount; i++) {
            auto it = data.find(std::string("base:") + kFields[i].name);
            if (it == data.end() || it->second.size() < 8) continue;
            unsigned long v = strtoul(it->second.c_str(), nullptr, 16);
            Color c = {(unsigned char)((v >> 24) & 0xFF), (unsigned char)((v >> 16) & 0xFF),
                       (unsigned char)((v >> 8) & 0xFF), (unsigned char)(v & 0xFF)};
            out.*(kFields[i].member) = c;
            any = true;
        }
        return any;
    };

    auto presetIt = data.find("preset");
    if (presetIt != data.end()) {
        int found = -1;
        if (presetIt->second != "Custom") {
            for (int i = 0; i < kPresetCount; i++) {
                if (presetIt->second == kPresets[i].name) { found = i; break; }
            }
        }
        if (found >= 0) {
            g_presetIndex = found;
            g_basePalette = kPresets[found].make();
        } else {
            UIPalette custom = MakeDarkPalette();
            bool haveColors = readBase(custom);
            if (presetIt->second == "Custom") {
                g_presetIndex = -1;
                g_basePalette = custom;
            } else if (haveColors) {
                g_presetIndex = -1;
                g_basePalette = custom;
                TraceLog(LOG_WARNING, "UITheme: theme \"%s\" no longer exists, kept its colors as a custom theme", presetIt->second.c_str());
            } else {
                g_presetIndex = 0;
                g_basePalette = kPresets[0].make();
                TraceLog(LOG_WARNING, "UITheme: theme \"%s\" not found, using Dark", presetIt->second.c_str());
            }
        }
    }

    ClearAllOverrides();
    for (int i = 0; i < kFieldCount; i++) {
        auto it = data.find(std::string("override:") + kFields[i].name);
        if (it == data.end() || it->second.size() < 8) continue;
        unsigned long v = strtoul(it->second.c_str(), nullptr, 16);
        Color c = {(unsigned char)((v >> 24) & 0xFF), (unsigned char)((v >> 16) & 0xFF),
                   (unsigned char)((v >> 8) & 0xFF), (unsigned char)(v & 0xFF)};
        g_hasOverride[i] = true;
        g_overrideValue[i] = c;
    }
    RecomputeEffectivePalette();
}

bool ExportToFile(const std::string& path) {
    std::unordered_map<std::string, std::string> data;
    for (int i = 0; i < kFieldCount; i++) {
        Color c = g_effectivePalette.*(kFields[i].member);
        char hex[9];
        snprintf(hex, sizeof(hex), "%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
        data[kFields[i].name] = hex;
    }
    return LayoutSerializer::Save(path, data);
}

bool ImportFromFile(const std::string& path) {
    std::unordered_map<std::string, std::string> data;
    if (!LayoutSerializer::Load(path, data)) return false;

    UIPalette custom = MakeDarkPalette();
    bool foundAny = false;
    for (int i = 0; i < kFieldCount; i++) {
        auto it = data.find(kFields[i].name);
        if (it == data.end() || it->second.size() < 8) continue;
        unsigned long v = strtoul(it->second.c_str(), nullptr, 16);
        Color c = {(unsigned char)((v >> 24) & 0xFF), (unsigned char)((v >> 16) & 0xFF),
                   (unsigned char)((v >> 8) & 0xFF), (unsigned char)(v & 0xFF)};
        custom.*(kFields[i].member) = c;
        foundAny = true;
    }
    if (!foundAny) return false;

    g_presetIndex = -1;
    g_basePalette = custom;
    ClearAllOverrides();
    return true;
}

}