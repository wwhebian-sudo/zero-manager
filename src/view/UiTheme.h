#pragma once

#include <cstdint>

namespace zeromanager::ui {

// Cardputer Zero LCD physical resolution
constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;

// Three-band layout (22 + 126 + 22 = 170)
constexpr int kTopBarHeight = 22;
constexpr int kContentHeight = 126;
constexpr int kHintBarHeight = 22;

// List geometry
constexpr int kVisibleListRows = 4;
constexpr int kRowHeight = 30;
constexpr int kHorizontalPad = 6;

// High-contrast dark palette (RGB hex for lv_color_hex)
constexpr uint32_t kBgColor = 0x101318;
constexpr uint32_t kBarColor = 0x1A1F28;
constexpr uint32_t kRowFocusColor = 0x243447;
constexpr uint32_t kAccentColor = 0x3B9EFF;
constexpr uint32_t kTextPrimary = 0xF0F4F8;
constexpr uint32_t kTextSecondary = 0x9AA5B4;
constexpr uint32_t kDangerColor = 0xEF5350;
constexpr uint32_t kSuccessColor = 0x4CAF50;
constexpr uint32_t kWarningColor = 0xFFB74D;

// Note for LVGL integration in CardputerZero/Template:
// To display Chinese characters cleanly on 320x170 when Language::ZH is active,
// bundle a compact CJK bitmap/TTF-converted LVGL font (e.g., 14px subset or Source Han Sans)
// and switch styles between the default ASCII font and the CJK font inside the Screen class.

} // namespace zeromanager::ui
