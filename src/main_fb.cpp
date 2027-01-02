#include "model/AppManagerModel.h"
#include "model/I18n.h"
#include "model/ShellRunner.h"
#include "model/SystemInfoModel.h"
#include "model/SystemToolsModel.h"
#include "view/UiTheme.h"
#include "viewmodel/MainViewModel.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <iomanip>
#include <iostream>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <set>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

namespace {

using namespace zeromanager;
using namespace zeromanager::ui;

std::atomic<bool> g_running{true};
std::atomic<bool> g_dirty{true};

// Interactive Hardware sub-modes (handled cleanly inside main_fb)
enum class HwMode {
    Menu,
    KeyTest,
    ScreenTest
};

HwMode g_hwMode = HwMode::Menu;
std::set<uint16_t> g_testedKeys;
uint16_t g_lastKeyCode = 0;
int g_escCountInKeyTest = 0;
int g_screenColorIdx = 0;

void HandleSignal(int) {
    g_running = false;
}

inline uint16_t RgbTo565(uint32_t rgb) {
    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8) & 0xFF;
    uint8_t b = rgb & 0xFF;
    return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

inline uint32_t BlendRgb(uint32_t bg, uint32_t fg, uint8_t alpha) {
    uint32_t inv = 255 - alpha;
    uint32_t r = (((bg >> 16) & 0xFF) * inv + ((fg >> 16) & 0xFF) * alpha) / 255;
    uint32_t g = (((bg >> 8) & 0xFF) * inv + ((fg >> 8) & 0xFF) * alpha) / 255;
    uint32_t b = ((bg & 0xFF) * inv + (fg & 0xFF) * alpha) / 255;
    return (r << 16) | (g << 8) | b;
}

bool DecodeUtf8(const std::string& s, size_t& idx, uint32_t& outCp) {
    if (idx >= s.size()) return false;
    uint8_t c = static_cast<uint8_t>(s[idx]);
    if (c < 0x80) {
        outCp = c;
        ++idx;
        return true;
    }
    if ((c & 0xE0) == 0xC0 && idx + 1 < s.size()) {
        outCp = ((c & 0x1F) << 6) | (static_cast<uint8_t>(s[idx + 1]) & 0x3F);
        idx += 2;
        return true;
    }
    if ((c & 0xF0) == 0xE0 && idx + 2 < s.size()) {
        outCp = ((c & 0x0F) << 12) |
                ((static_cast<uint8_t>(s[idx + 1]) & 0x3F) << 6) |
                (static_cast<uint8_t>(s[idx + 2]) & 0x3F);
        idx += 3;
        return true;
    }
    if ((c & 0xF8) == 0xF0 && idx + 3 < s.size()) {
        outCp = ((c & 0x07) << 18) |
                ((static_cast<uint8_t>(s[idx + 1]) & 0x3F) << 12) |
                ((static_cast<uint8_t>(s[idx + 2]) & 0x3F) << 6) |
                (static_cast<uint8_t>(s[idx + 3]) & 0x3F);
        idx += 4;
        return true;
    }
    outCp = '?';
    ++idx;
    return true;
}

class FbCanvas {
public:
    FbCanvas() = default;
    ~FbCanvas() { Close(); }

    bool Open(const char* fbPath) {
        fd_ = open(fbPath, O_RDWR);
        if (fd_ < 0) return false;

        if (ioctl(fd_, FBIOGET_FSCREENINFO, &finfo_) != 0 ||
            ioctl(fd_, FBIOGET_VSCREENINFO, &vinfo_) != 0) {
            Close();
            return false;
        }

        width_ = static_cast<int>(vinfo_.xres);
        height_ = static_cast<int>(vinfo_.yres);
        bpp_ = static_cast<int>(vinfo_.bits_per_pixel);
        mapSize_ = finfo_.smem_len;

        fbMem_ = static_cast<uint8_t*>(mmap(nullptr, mapSize_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0));
        if (fbMem_ == MAP_FAILED) {
            fbMem_ = nullptr;
            Close();
            return false;
        }

        backbuf_.assign(static_cast<size_t>(width_ * height_), kBgColor);
        return true;
    }

    void Close() {
        if (fbMem_) {
            munmap(fbMem_, mapSize_);
            fbMem_ = nullptr;
        }
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
    }

    bool LoadFont(int pixelSize) {
        if (FT_Init_FreeType(&ftLib_) != 0) return false;
        const char* candidates[] = {
            "/usr/share/zero-manager/font.ttf",
            "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
            "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            nullptr
        };
        for (int i = 0; candidates[i] != nullptr; ++i) {
            if (access(candidates[i], R_OK) == 0) {
                if (FT_New_Face(ftLib_, candidates[i], 0, &ftFace_) == 0) {
                    FT_Set_Pixel_Sizes(ftFace_, 0, static_cast<FT_UInt>(pixelSize));
                    return true;
                }
            }
        }
        return false;
    }

    int Width() const { return width_; }
    int Height() const { return height_; }

    void Clear(uint32_t color) {
        std::fill(backbuf_.begin(), backbuf_.end(), color);
    }

    void SetPixel(int x, int y, uint32_t color) {
        if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
        backbuf_[static_cast<size_t>(y * width_ + x)] = color;
    }

    void FillRect(int x, int y, int w, int h, uint32_t color) {
        for (int yy = y; yy < y + h; ++yy) {
            for (int xx = x; xx < x + w; ++xx) {
                SetPixel(xx, yy, color);
            }
        }
    }

    void DrawRectBorder(int x, int y, int w, int h, uint32_t color) {
        FillRect(x, y, w, 1, color);
        FillRect(x, y + h - 1, w, 1, color);
        FillRect(x, y, 1, h, color);
        FillRect(x + w - 1, y, 1, h, color);
    }

    int MeasureText(const std::string& text) {
        if (!ftFace_) return 0;
        int penX = 0;
        size_t idx = 0;
        uint32_t cp = 0;
        while (DecodeUtf8(text, idx, cp)) {
            if (FT_Load_Char(ftFace_, cp, FT_LOAD_DEFAULT) == 0) {
                penX += static_cast<int>(ftFace_->glyph->advance.x >> 6);
            }
        }
        return penX;
    }

    void DrawText(int x, int baselineY, const std::string& text, uint32_t color, int maxWidth = 0) {
        if (!ftFace_) return;
        int penX = x;
        const int limitX = (maxWidth > 0) ? (x + maxWidth) : width_;
        size_t idx = 0;
        uint32_t cp = 0;

        while (DecodeUtf8(text, idx, cp)) {
            if (FT_Load_Char(ftFace_, cp, FT_LOAD_RENDER) != 0) continue;
            FT_GlyphSlot g = ftFace_->glyph;
            int adv = static_cast<int>(g->advance.x >> 6);
            if (penX + adv > limitX) break;

            for (unsigned int row = 0; row < g->bitmap.rows; ++row) {
                for (unsigned int col = 0; col < g->bitmap.width; ++col) {
                    uint8_t a = g->bitmap.buffer[row * g->bitmap.pitch + col];
                    if (a == 0) continue;
                    int px = penX + g->bitmap_left + static_cast<int>(col);
                    int py = baselineY - g->bitmap_top + static_cast<int>(row);
                    if (px < 0 || py < 0 || px >= width_ || py >= height_) continue;
                    uint32_t& dst = backbuf_[static_cast<size_t>(py * width_ + px)];
                    dst = BlendRgb(dst, color, a);
                }
            }
            penX += adv;
        }
    }

    void DrawTextRight(int rightX, int baselineY, const std::string& text, uint32_t color) {
        int tw = MeasureText(text);
        DrawText(rightX - tw, baselineY, text, color);
    }

    void Present() {
        if (!fbMem_) return;
        if (bpp_ == 16) {
            for (int y = 0; y < height_; ++y) {
                uint16_t* dstRow = reinterpret_cast<uint16_t*>(fbMem_ + y * finfo_.line_length);
                const uint32_t* srcRow = &backbuf_[static_cast<size_t>(y * width_)];
                for (int x = 0; x < width_; ++x) {
                    dstRow[x] = RgbTo565(srcRow[x]);
                }
            }
        } else if (bpp_ == 32) {
            for (int y = 0; y < height_; ++y) {
                uint32_t* dstRow = reinterpret_cast<uint32_t*>(fbMem_ + y * finfo_.line_length);
                const uint32_t* srcRow = &backbuf_[static_cast<size_t>(y * width_)];
                std::memcpy(dstRow, srcRow, static_cast<size_t>(width_) * 4);
            }
        }
    }

private:
    int fd_ = -1;
    struct fb_fix_screeninfo finfo_{};
    struct fb_var_screeninfo vinfo_{};
    int width_ = kScreenWidth;
    int height_ = kScreenHeight;
    int bpp_ = 16;
    size_t mapSize_ = 0;
    uint8_t* fbMem_ = nullptr;
    std::vector<uint32_t> backbuf_;
    FT_Library ftLib_ = nullptr;
    FT_Face ftFace_ = nullptr;
};

char KeyCodeToChar(uint16_t code, bool shift) {
    static const char* kLetters = "qwertyuiop";
    if (code >= KEY_Q && code <= KEY_P) {
        char c = kLetters[code - KEY_Q];
        return shift ? static_cast<char>(c - 'a' + 'A') : c;
    }
    static const char* kHome = "asdfghjkl";
    if (code >= KEY_A && code <= KEY_L) {
        char c = kHome[code - KEY_A];
        return shift ? static_cast<char>(c - 'a' + 'A') : c;
    }
    static const char* kBottom = "zxcvbnm";
    if (code >= KEY_Z && code <= KEY_M) {
        char c = kBottom[code - KEY_Z];
        return shift ? static_cast<char>(c - 'a' + 'A') : c;
    }
    if (code >= KEY_1 && code <= KEY_9) return static_cast<char>('1' + (code - KEY_1));
    if (code == KEY_0) return '0';
    if (code == KEY_MINUS) return '-';
    if (code == KEY_SPACE) return ' ';
    return 0;
}

void DrawRow(FbCanvas& fb, int slot, const std::string& left, const std::string& right, bool selected, uint32_t rightColor) {
    const int y = kTopBarHeight + 2 + slot * (kRowHeight + 1);
    fb.FillRect(2, y, fb.Width() - 4, kRowHeight, selected ? kRowFocusColor : kBgColor);
    if (selected) {
        fb.DrawRectBorder(2, y, fb.Width() - 4, kRowHeight, kAccentColor);
    }
    const int textBaseline = y + 20;
    const int rightW = right.empty() ? 0 : fb.MeasureText(right) + 12;
    fb.DrawText(8, textBaseline, selected ? ("> " + left) : ("  " + left), kTextPrimary, fb.Width() - 20 - rightW);
    if (!right.empty()) {
        fb.DrawTextRight(fb.Width() - 10, textBaseline, right, rightColor);
    }
}

void RenderLoadingOverlay(FbCanvas& fb, Language lang) {
    const int mw = 210;
    const int mh = 54;
    const int mx = (fb.Width() - mw) / 2;
    const int my = (fb.Height() - mh) / 2;
    fb.FillRect(mx, my, mw, mh, kBarColor);
    fb.DrawRectBorder(mx, my, mw, mh, kAccentColor);
    std::string msg = (lang == Language::ZH) ? "正在扫描，请稍候..." : "Loading, please wait...";
    int tw = fb.MeasureText(msg);
    fb.DrawText(mx + (mw - tw) / 2, my + 32, msg, kTextPrimary);
    fb.Present();
}

struct KeyCap {
    uint16_t code;
    const char* label;
};

void RenderKeyTester(FbCanvas& fb, Language lang) {
    fb.Clear(kBgColor);
    fb.FillRect(0, 0, fb.Width(), kTopBarHeight, kBarColor);
    const bool zh = (lang == Language::ZH);
    fb.DrawText(kHorizontalPad, 16, zh ? "46 键键盘测试" : "46-Key Tester", kTextPrimary);
    fb.DrawTextRight(fb.Width() - kHorizontalPad, 16,
                     std::to_string(g_testedKeys.size()) + " keys", kSuccessColor);

    static const std::vector<std::vector<KeyCap>> rows = {
        {{KEY_ESC, "E"}, {KEY_1, "1"}, {KEY_2, "2"}, {KEY_3, "3"}, {KEY_4, "4"}, {KEY_5, "5"},
         {KEY_6, "6"}, {KEY_7, "7"}, {KEY_8, "8"}, {KEY_9, "9"}, {KEY_0, "0"}, {KEY_BACKSPACE, "<"}},
        {{KEY_TAB, "T"}, {KEY_Q, "Q"}, {KEY_W, "W"}, {KEY_E, "E"}, {KEY_R, "R"}, {KEY_T, "T"},
         {KEY_Y, "Y"}, {KEY_U, "U"}, {KEY_I, "I"}, {KEY_O, "O"}, {KEY_P, "P"}},
        {{KEY_A, "A"}, {KEY_S, "S"}, {KEY_D, "D"}, {KEY_F, "F"}, {KEY_G, "G"},
         {KEY_H, "H"}, {KEY_J, "J"}, {KEY_K, "K"}, {KEY_L, "L"}, {KEY_ENTER, "OK"}},
        {{KEY_LEFTSHIFT, "SH"}, {KEY_Z, "Z"}, {KEY_X, "X"}, {KEY_C, "C"}, {KEY_V, "V"},
         {KEY_B, "B"}, {KEY_N, "N"}, {KEY_M, "M"}, {KEY_SPACE, "SP"}}
    };

    int startY = 30;
    int cellH = 22;
    int gap = 3;
    for (size_t r = 0; r < rows.size(); ++r) {
        const auto& row = rows[r];
        int cellW = (fb.Width() - 16 - static_cast<int>(row.size() - 1) * gap) / static_cast<int>(row.size());
        int x = 8;
        int y = startY + static_cast<int>(r) * (cellH + 4);
        for (const auto& k : row) {
            bool tested = g_testedKeys.count(k.code) > 0;
            bool last = (k.code == g_lastKeyCode && g_lastKeyCode != 0);
            uint32_t bg = last ? kWarningColor : (tested ? kSuccessColor : kBarColor);
            uint32_t fg = (last || tested) ? 0x000000 : kTextPrimary;
            fb.FillRect(x, y, cellW, cellH, bg);
            fb.DrawRectBorder(x, y, cellW, cellH, tested ? kSuccessColor : kAccentColor);
            int tw = fb.MeasureText(k.label);
            fb.DrawText(x + (cellW - tw) / 2, y + 15, k.label, fg);
            x += cellW + gap;
        }
    }

    const int hintY = kTopBarHeight + kContentHeight;
    fb.FillRect(0, hintY, fb.Width(), kHintBarHeight, kBarColor);
    fb.DrawText(kHorizontalPad, hintY + 15,
                zh ? "按任意键测试   连按两次 [Esc] 退出" : "Press keys to test   Press [Esc] x2 to exit",
                kAccentColor);
    fb.Present();
}

void RenderScreenTester(FbCanvas& fb, Language lang) {
    static const uint32_t kColors[] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x000000};
    static const char* kNamesEn[] = {"RED", "GREEN", "BLUE", "WHITE", "BLACK"};
    static const char* kNamesZh[] = {"红色", "绿色", "蓝色", "白色", "黑色"};
    const int idx = g_screenColorIdx % 5;
    fb.Clear(kColors[idx]);
    uint32_t textCol = (idx == 3 || idx == 1) ? 0x000000 : 0xFFFFFF;
    std::string label = (lang == Language::ZH)
        ? (std::string(kNamesZh[idx]) + "  [Enter] 切色  [Esc] 退出")
        : (std::string(kNamesEn[idx]) + "  [Enter] Next  [Esc] Exit");
    fb.DrawText(10, 22, label, textCol);
    fb.Present();
}

void RenderUI(FbCanvas& fb, const MainViewModel& vm, int animTick = 0) {
    if (vm.GetScreen() == ScreenId::Hardware) {
        if (g_hwMode == HwMode::KeyTest) {
            RenderKeyTester(fb, vm.GetLanguage());
            return;
        }
        if (g_hwMode == HwMode::ScreenTest) {
            RenderScreenTester(fb, vm.GetLanguage());
            return;
        }
    }

    const bool zh = (vm.GetLanguage() == Language::ZH);
    fb.Clear(kBgColor);

    // Top Bar
    fb.FillRect(0, 0, fb.Width(), kTopBarHeight, kBarColor);
    std::string topLeft, topRight;
    switch (vm.GetScreen()) {
        case ScreenId::Home:
            topLeft = I18n::Tr(StrKey::AppTitle);
            topRight = "v1.4.0";
            break;
        case ScreenId::Health: {
            const auto& hr = vm.GetHealthReport();
            topLeft = I18n::Tr(StrKey::MenuHealth);
            topRight = std::to_string(hr.score) + " · " + hr.grade;
            break;
        }
        case ScreenId::Tasks: {
            const auto& st = vm.GetSystemStatus();
            topLeft = I18n::Tr(StrKey::MenuTasks);
            topRight = std::to_string(st.memUsedMB) + "/" + std::to_string(st.memTotalMB) + " MB";
            break;
        }
        case ScreenId::Apps:
            topLeft = std::string(I18n::Tr(StrKey::MenuApps)) + " (" + std::to_string(vm.GetFilteredApps().size()) + ")";
            topRight = vm.IsSearchActive() ? ("/" + vm.GetSearchQuery() + "_") : "";
            break;
        case ScreenId::Fix: {
            size_t issues = vm.GetBrokenPackages().size() + vm.GetOrphanIcons().size() + vm.GetLeftoverConfigs().size();
            topLeft = I18n::Tr(StrKey::MenuFix);
            topRight = std::to_string(issues) + (zh ? " 项提醒" : " alerts");
            break;
        }
        case ScreenId::Network:
            topLeft = I18n::Tr(StrKey::MenuNetwork);
            topRight = vm.GetNetworkReport().allPassed ? "OK" : "CHECK";
            break;
        case ScreenId::Storage: {
            uint64_t cacheMB = vm.GetAptCacheBytes() / (1024ULL * 1024ULL);
            topLeft = I18n::Tr(StrKey::MenuStorage);
            topRight = std::to_string(cacheMB) + " MB";
            break;
        }
        case ScreenId::DiskAnalyzer:
            topLeft = I18n::Tr(StrKey::MenuDiskAnalyzer);
            topRight = std::to_string(vm.GetDiskEntries().size());
            break;
        case ScreenId::Hardware:
            topLeft = I18n::Tr(StrKey::MenuHardware);
            topRight = std::to_string(static_cast<int>(vm.GetSystemStatus().cpuTempC)) + " C";
            break;
        case ScreenId::Startup:
            topLeft = I18n::Tr(StrKey::MenuStartup);
            topRight = std::to_string(vm.GetStartupServices().size());
            break;
        case ScreenId::Backup:
            topLeft = I18n::Tr(StrKey::MenuBackup);
            topRight = std::to_string(vm.GetBackupPackages().size());
            break;
        case ScreenId::Status:
            topLeft = I18n::Tr(StrKey::MenuStatus);
            topRight = vm.GetSystemStatus().FormatUptime();
            break;
    }
    fb.DrawText(kHorizontalPad, 16, topLeft, kTextPrimary);
    fb.DrawTextRight(fb.Width() - kHorizontalPad, 16, topRight, kTextSecondary);

    // Content
    const int cursor = vm.GetCursor();
    if (vm.GetScreen() == ScreenId::Home) {
        struct Item { StrKey key; std::string desc; };
        const Item items[] = {
            {StrKey::MenuHealth, I18n::Tr(StrKey::MenuHealthDesc)},
            {StrKey::MenuTasks, I18n::Tr(StrKey::MenuTasksDesc)},
            {StrKey::MenuApps, I18n::Tr(StrKey::MenuAppsDesc)},
            {StrKey::MenuFix, I18n::Tr(StrKey::MenuFixDesc)},
            {StrKey::MenuNetwork, I18n::Tr(StrKey::MenuNetworkDesc)},
            {StrKey::MenuStorage, I18n::Tr(StrKey::MenuStorageDesc)},
            {StrKey::MenuDiskAnalyzer, I18n::Tr(StrKey::MenuDiskAnalyzerDesc)},
            {StrKey::MenuHardware, I18n::Tr(StrKey::MenuHardwareDesc)},
            {StrKey::MenuStartup, I18n::Tr(StrKey::MenuStartupDesc)},
            {StrKey::MenuBackup, I18n::Tr(StrKey::MenuBackupDesc)},
            {StrKey::MenuStatus, I18n::Tr(StrKey::MenuStatusDesc)},
            {StrKey::MenuLanguage, "EN / 中文"}
        };
        const int count = 12;
        const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
        for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
            int idx = start + slot;
            DrawRow(fb, slot, I18n::Tr(items[idx].key), items[idx].desc, idx == cursor, kTextSecondary);
        }
    } else if (vm.GetScreen() == ScreenId::Health) {
        const auto& hr = vm.GetHealthReport();
        if (hr.issues.empty()) {
            DrawRow(fb, 0, std::to_string(hr.score) + " / 100  " + hr.grade, "OK", false, kSuccessColor);
            DrawRow(fb, 1, zh ? "系统状态非常健康!" : "System looks great!", "", false, kTextSecondary);
        } else {
            const int count = static_cast<int>(hr.issues.size());
            const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
            for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
                int idx = start + slot;
                const auto& iss = hr.issues[static_cast<size_t>(idx)];
                DrawRow(fb, slot, iss.title, "-" + std::to_string(iss.penalty), idx == cursor, kWarningColor);
            }
        }
    } else if (vm.GetScreen() == ScreenId::Tasks) {
        const auto& procs = vm.GetProcesses();
        const int count = static_cast<int>(procs.size());
        if (count == 0) {
            DrawRow(fb, 0, zh ? "未读取到进程列表" : "No processes found", "", false, kTextSecondary);
        } else {
            const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
            for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
                int idx = start + slot;
                const auto& p = procs[static_cast<size_t>(idx)];
                std::string label = p.name + " (" + std::to_string(p.pid) + ")";
                std::string right = (p.protectedProc ? "[L] " : "") + SystemToolsModel::FormatSizeKB(p.rssKB);
                DrawRow(fb, slot, label, right, idx == cursor, p.protectedProc ? kWarningColor : kAccentColor);
            }
        }
    } else if (vm.GetScreen() == ScreenId::Apps) {
        const auto& apps = vm.GetFilteredApps();
        const int count = static_cast<int>(apps.size());
        if (count == 0) {
            fb.DrawText(16, kTopBarHeight + 56, zh ? "没有匹配的应用" : "No apps found", kTextSecondary);
        } else {
            const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
            for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
                int idx = start + slot;
                const auto& app = apps[static_cast<size_t>(idx)];
                const std::string favKey = app.desktopPath.empty() ? app.name : app.desktopPath;
                const bool isFav = vm.IsFavorite(favKey);
                std::string title = isFav ? ("* " + app.name) : app.name;
                std::string right = (app.installedSizeKB > 0)
                    ? AppManagerModel::FormatSizeKB(app.installedSizeKB)
                    : (app.version.empty() ? "—" : ("v" + app.version));
                if (app.hidden) right = "[HID] " + right;
                uint32_t col = isFav ? kWarningColor : (app.brokenPkg ? kDangerColor : kTextSecondary);
                DrawRow(fb, slot, title, right, idx == cursor, col);
            }
        }
    } else if (vm.GetScreen() == ScreenId::Fix) {
        size_t brokenCount = vm.GetBrokenPackages().size();
        size_t orphanCount = vm.GetOrphanIcons().size();
        size_t leftoverCount = vm.GetLeftoverConfigs().size();
        const int count = 5;
        const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
        for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
            int idx = start + slot;
            if (idx == 0) DrawRow(fb, slot, I18n::Tr(StrKey::FixRepairDpkg), "apt -f", idx == cursor, kAccentColor);
            else if (idx == 1) DrawRow(fb, slot, I18n::Tr(StrKey::FixBrokenPkgs), std::to_string(brokenCount), idx == cursor, brokenCount > 0 ? kDangerColor : kSuccessColor);
            else if (idx == 2) DrawRow(fb, slot, I18n::Tr(StrKey::FixOrphanIcons), std::to_string(orphanCount), idx == cursor, orphanCount > 0 ? kWarningColor : kSuccessColor);
            else if (idx == 3) DrawRow(fb, slot, zh ? "残留配置 (仅检测)" : "Leftover Cfg (info)", std::to_string(leftoverCount), idx == cursor, leftoverCount > 0 ? kWarningColor : kSuccessColor);
            else if (idx == 4) DrawRow(fb, slot, I18n::Tr(StrKey::FixReloadHome), "APPLaunch", idx == cursor, kAccentColor);
        }
    } else if (vm.GetScreen() == ScreenId::Network) {
        const auto& rep = vm.GetNetworkReport();
        const int count = static_cast<int>(rep.steps.size());
        const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
        for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
            int idx = start + slot;
            const auto& st = rep.steps[static_cast<size_t>(idx)];
            DrawRow(fb, slot, st.label, st.detail, idx == cursor, st.passed ? kSuccessColor : kDangerColor);
        }
    } else if (vm.GetScreen() == ScreenId::Storage) {
        uint64_t cacheMB = vm.GetAptCacheBytes() / (1024ULL * 1024ULL);
        const auto& bench = vm.GetLastBenchmark();
        std::string benchRight = bench.success ? bench.message : "8MB";
        DrawRow(fb, 0, I18n::Tr(StrKey::StorageAptCache), std::to_string(cacheMB) + " MB", cursor == 0, kTextSecondary);
        DrawRow(fb, 1, I18n::Tr(StrKey::MenuDiskAnalyzer), zh ? "查看占用" : "inspect", cursor == 1, kAccentColor);
        DrawRow(fb, 2, zh ? "TF 卡读写测速" : "TF Speed Test", benchRight, cursor == 2, bench.success ? kSuccessColor : kAccentColor);
    } else if (vm.GetScreen() == ScreenId::DiskAnalyzer) {
        const auto& entries = vm.GetDiskEntries();
        const int count = static_cast<int>(entries.size());
        if (count == 0) {
            DrawRow(fb, 0, zh ? "未发现大文件或目录" : "Directory empty", "", false, kTextSecondary);
        } else {
            const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
            for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
                int idx = start + slot;
                const auto& e = entries[static_cast<size_t>(idx)];
                std::string label = (e.isDir ? "[D] " : "[F] ") + e.name;
                DrawRow(fb, slot, label, SystemToolsModel::FormatSizeKB(e.sizeKB), idx == cursor, e.isDir ? kAccentColor : kTextSecondary);
            }
        }
    } else if (vm.GetScreen() == ScreenId::Hardware) {
        const auto& st = vm.GetSystemStatus();
        std::ostringstream info;
        info << "CPU " << static_cast<int>(st.cpuTempC) << "C  RAM " << st.memUsedMB << "/" << st.memTotalMB << "MB";
        DrawRow(fb, 0, info.str(), vm.GetKernelVersion().substr(0, 12), false, kTextSecondary);
        DrawRow(fb, 1, zh ? "46 键键盘测试" : "46-Key Tester", "test", cursor == 0, kAccentColor);
        DrawRow(fb, 2, zh ? "屏幕坏点/色彩测试" : "Screen Color Test", "RGB", cursor == 1, kAccentColor);
        DrawRow(fb, 3, zh ? "运行时间" : "Uptime", st.FormatUptime(), false, kSuccessColor);
    } else if (vm.GetScreen() == ScreenId::Startup) {
        const auto& svcs = vm.GetStartupServices();
        const int count = static_cast<int>(svcs.size());
        if (count == 0) {
            DrawRow(fb, 0, zh ? "无已启用自启项" : "No enabled services", "", false, kTextSecondary);
        } else {
            const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
            for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
                int idx = start + slot;
                const auto& svc = svcs[static_cast<size_t>(idx)];
                std::string badge = svc.essential ? "[LOCK]" : "[OPT]";
                DrawRow(fb, slot, svc.unitName, badge, idx == cursor, svc.essential ? kWarningColor : kSuccessColor);
            }
        }
    } else if (vm.GetScreen() == ScreenId::Backup) {
        DrawRow(fb, 0, zh ? "导出应用清单" : "Export App List", "TXT", cursor == 0, kAccentColor);
        DrawRow(fb, 1, zh ? "重新读取备份" : "Reload Backup", std::to_string(vm.GetBackupPackages().size()), cursor == 1, kTextSecondary);
        DrawRow(fb, 2, vm.GetBackupNotice(), "", false, kSuccessColor);
    } else if (vm.GetScreen() == ScreenId::Status) {
        DrawRow(fb, 0, zh ? "一键网络校时" : "Sync Time (NTP)", "sync", cursor == 0, kAccentColor);
        DrawRow(fb, 1, zh ? "一键重启桌面" : "Restart Desktop", "APPLaunch", cursor == 1, kSuccessColor);
        DrawRow(fb, 2, zh ? "安全重启设备" : "Safe Reboot", "reboot", cursor == 2, kWarningColor);
        DrawRow(fb, 3, zh ? "安全关机" : "Safe Shutdown", "off", cursor == 3, kDangerColor);
    }

    // Hint Bar
    const int hintY = kTopBarHeight + kContentHeight;
    fb.FillRect(0, hintY, fb.Width(), kHintBarHeight, kBarColor);
    std::string hint;
    if (vm.GetModal() == ModalType::Result) {
        hint = zh ? "[Enter/Esc] 关闭   [Tab] 日志" : "[Enter/Esc] Close   [Tab] Log";
    } else if (vm.GetModal() == ModalType::AppInfo) {
        hint = zh ? "[Enter/Esc] 返回" : "[Enter/Esc] Close";
    } else if (vm.GetModal() == ModalType::Progress) {
        hint = std::string(I18n::Tr(StrKey::HintShowLog)) + "   " + I18n::Tr(StrKey::HintConfirm);
    } else if (vm.GetModal() != ModalType::None) {
        hint = std::string(I18n::Tr(StrKey::HintConfirm)) + "   " + I18n::Tr(StrKey::HintCancel);
    } else if (vm.GetScreen() == ScreenId::Home) {
        const std::string langHint = zh ? "[Tab] EN" : "[Tab] 中文";
        hint = std::string(I18n::Tr(StrKey::HintOpen)) + "  " + langHint + "  " + I18n::Tr(StrKey::HintExit);
    } else if (vm.GetScreen() == ScreenId::Apps) {
        hint = std::string(I18n::Tr(StrKey::HintActions)) + "  " + I18n::Tr(StrKey::HintSearch) + "  " + I18n::Tr(StrKey::HintBack);
    } else if (vm.GetScreen() == ScreenId::Tasks) {
        hint = zh ? "[Enter] 结束  [Tab] 刷新  [Esc] 返回" : "[Enter] Stop  [Tab] Refresh  [Esc] Back";
    } else {
        hint = std::string(I18n::Tr(StrKey::HintOpen)) + "   " + I18n::Tr(StrKey::HintBack);
    }
    fb.DrawText(kHorizontalPad, hintY + 15, hint, kAccentColor);

    // Modal overlay
    const ModalType modal = vm.GetModal();
    if (modal != ModalType::None) {
        const int mw = fb.Width() - 32;
        const int mh = 112;
        const int mx = (fb.Width() - mw) / 2;
        const int my = (fb.Height() - mh) / 2;
        fb.FillRect(mx, my, mw, mh, kBarColor);
        fb.DrawRectBorder(mx, my, mw, mh, kAccentColor);

        if (modal == ModalType::AppActions) {
            const auto& acts = vm.GetAppActions();
            for (size_t i = 0; i < acts.size() && i < 4; ++i) {
                bool sel = (static_cast<int>(i) == vm.GetModalCursor());
                int ry = my + 24 + static_cast<int>(i) * 23;
                if (sel) fb.FillRect(mx + 6, ry - 14, mw - 12, 21, kRowFocusColor);
                fb.DrawText(mx + 12, ry, (sel ? "> " : "  ") + acts[i].label, kTextPrimary, mw - 24);
            }
        } else if (modal == ModalType::AppInfo) {
            const auto& app = vm.GetSelectedApp();
            fb.DrawText(mx + 12, my + 22, app.name, kAccentColor, mw - 24);
            fb.DrawText(mx + 12, my + 44, "Pkg: " + (app.packageName.empty() ? "local" : app.packageName), kTextPrimary, mw - 24);
            fb.DrawText(mx + 12, my + 64, "Ver: " + (app.version.empty() ? "-" : app.version) +
                        "  Size: " + (app.installedSizeKB > 0 ? AppManagerModel::FormatSizeKB(app.installedSizeKB) : "-"),
                        kTextSecondary, mw - 24);
            fb.DrawText(mx + 12, my + 86, app.execBinary, kTextSecondary, mw - 24);
        } else if (modal == ModalType::Confirm) {
            fb.DrawText(mx + 12, my + 24, vm.GetConfirmTitle(), kWarningColor, mw - 24);
            fb.DrawText(mx + 12, my + 50, vm.GetConfirmMessage(), kTextPrimary, mw - 24);

            bool cancelSel = (vm.GetModalCursor() == 0);
            int by = my + 74;
            fb.FillRect(mx + 22, by, 96, 24, cancelSel ? kRowFocusColor : kBgColor);
            if (cancelSel) fb.DrawRectBorder(mx + 22, by, 96, 24, kAccentColor);
            fb.DrawText(mx + 42, by + 17, zh ? "取消" : "Cancel", kTextPrimary);

            fb.FillRect(mx + mw - 118, by, 96, 24, !cancelSel ? kDangerColor : kBgColor);
            if (!cancelSel) fb.DrawRectBorder(mx + mw - 118, by, 96, 24, kTextPrimary);
            fb.DrawText(mx + mw - 92, by + 17, zh ? "确认" : "OK", kTextPrimary);
        } else {
            const TaskState task = vm.GetTaskSnapshot();
            static const char* kDots[] = {"", ".", "..", "..."};
            std::string title = task.title;
            if (task.running) {
                title += kDots[animTick % 4];
            }
            fb.DrawText(mx + 12, my + 22, title, task.finished ? (task.success ? kSuccessColor : kDangerColor) : kAccentColor, mw - 24);
            if (task.showLog) {
                int ly = my + 42;
                size_t start = task.logLines.size() > 3 ? task.logLines.size() - 3 : 0;
                for (size_t i = start; i < task.logLines.size(); ++i) {
                    fb.DrawText(mx + 12, ly, task.logLines[i], kTextSecondary, mw - 24);
                    ly += 20;
                }
            } else {
                int barW = mw - 24;
                int fillW = (barW * task.progressPercent) / 100;
                fb.FillRect(mx + 12, my + 34, barW, 12, kBgColor);
                fb.FillRect(mx + 12, my + 34, fillW, 12, task.finished && !task.success ? kDangerColor : kAccentColor);
                if (task.running && barW > 36) {
                    int shimmerW = 28;
                    int shimmerX = (animTick * 18) % (barW - shimmerW);
                    fb.FillRect(mx + 12 + shimmerX, my + 34, shimmerW, 12, kSuccessColor);
                }
                fb.DrawText(mx + 12, my + 68, task.statusLine, kTextPrimary, mw - 24);
                if (!task.errorHint.empty()) {
                    fb.DrawText(mx + 12, my + 90, task.errorHint, kWarningColor, mw - 24);
                }
            }
        }
    }

    fb.Present();
}

} // namespace

int main() {
    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    FbCanvas fb;
    if (!fb.Open("/dev/fb_lcd") && !fb.Open("/dev/fb0")) {
        std::cerr << "Failed to open framebuffer (/dev/fb_lcd or /dev/fb0)" << std::endl;
        return 1;
    }
    fb.LoadFont(13);

    int kbdFd = open("/dev/input/cardputer-zero-internal", O_RDONLY | O_NONBLOCK);
    if (kbdFd < 0) {
        kbdFd = open("/dev/input/event3", O_RDONLY | O_NONBLOCK);
    }
    bool grabbed = false;
    if (kbdFd >= 0) {
        if (ioctl(kbdFd, EVIOCGRAB, 1) == 0) {
            grabbed = true;
        }
    }

    ShellRunner runner;
    AppManagerModel model(runner);
    MainViewModel vm(model);
    vm.SetOnChange([]() { g_dirty = true; });

    bool shiftHeld = false;
    int animTick = 0;
    int idleTicks = 0;

    while (g_running) {
        if (g_dirty.exchange(false)) {
            RenderUI(fb, vm, animTick);
        }

        if (kbdFd >= 0) {
            struct pollfd pfd{kbdFd, POLLIN, 0};
            int pr = poll(&pfd, 1, 50);
            if (pr == 0 && vm.GetModal() == ModalType::Progress) {
                ++idleTicks;
                if (idleTicks >= 6) {
                    idleTicks = 0;
                    ++animTick;
                    g_dirty = true;
                }
            }
            if (pr > 0 && (pfd.revents & POLLIN)) {
                struct input_event ev{};
                while (read(kbdFd, &ev, sizeof(ev)) == sizeof(ev)) {
                    if (ev.type != EV_KEY) continue;
                    if (ev.code == KEY_LEFTSHIFT || ev.code == KEY_RIGHTSHIFT) {
                        shiftHeld = (ev.value != 0);
                        if (g_hwMode == HwMode::KeyTest && ev.value != 0) {
                            g_testedKeys.insert(ev.code);
                            g_lastKeyCode = ev.code;
                            g_escCountInKeyTest = 0;
                            g_dirty = true;
                        }
                        continue;
                    }
                    if (ev.value == 0) continue;

                    // Hardware Interactive Sub-modes
                    if (vm.GetScreen() == ScreenId::Hardware && g_hwMode == HwMode::KeyTest) {
                        g_testedKeys.insert(ev.code);
                        g_lastKeyCode = ev.code;
                        if (ev.code == KEY_ESC) {
                            ++g_escCountInKeyTest;
                            if (g_escCountInKeyTest >= 2) {
                                g_hwMode = HwMode::Menu;
                                g_escCountInKeyTest = 0;
                            }
                        } else {
                            g_escCountInKeyTest = 0;
                        }
                        g_dirty = true;
                        continue;
                    }
                    if (vm.GetScreen() == ScreenId::Hardware && g_hwMode == HwMode::ScreenTest) {
                        if (ev.code == KEY_ESC) {
                            g_hwMode = HwMode::Menu;
                        } else {
                            g_screenColorIdx = (g_screenColorIdx + 1) % 5;
                        }
                        g_dirty = true;
                        continue;
                    }

                    if (ev.code == KEY_UP || ev.code == KEY_LEFT) {
                        vm.MoveSelection(-1);
                    } else if (ev.code == KEY_DOWN || ev.code == KEY_RIGHT) {
                        vm.MoveSelection(1);
                    } else if (!vm.IsSearchActive() && (ev.code == KEY_F || ev.code == KEY_Z)) {
                        // Cardputer Zero native arrow cluster: F=Up, X=Down, Z=Left, C=Right
                        vm.MoveSelection(-1);
                    } else if (!vm.IsSearchActive() && (ev.code == KEY_X || ev.code == KEY_C)) {
                        vm.MoveSelection(1);
                    } else if (ev.code == KEY_ENTER || ev.code == KEY_KPENTER ||
                               (!vm.IsSearchActive() && ev.code == KEY_SPACE)) {
                        if (vm.GetScreen() == ScreenId::Hardware && vm.GetModal() == ModalType::None) {
                            if (vm.GetCursor() == 0) {
                                g_hwMode = HwMode::KeyTest;
                                g_testedKeys.clear();
                                g_lastKeyCode = 0;
                                g_escCountInKeyTest = 0;
                                g_dirty = true;
                                continue;
                            }
                            if (vm.GetCursor() == 1) {
                                g_hwMode = HwMode::ScreenTest;
                                g_screenColorIdx = 0;
                                g_dirty = true;
                                continue;
                            }
                        }
                        if (vm.GetScreen() == ScreenId::Home && vm.GetModal() == ModalType::None &&
                            vm.GetCursor() <= 6) {
                            RenderLoadingOverlay(fb, vm.GetLanguage());
                        }
                        vm.OnEnter();
                    } else if (ev.code == KEY_TAB) {
                        vm.OnTab();
                    } else if (ev.code == KEY_ESC) {
                        if (!vm.OnBack()) {
                            g_running = false;
                        }
                    } else if (ev.code == KEY_BACKSPACE) {
                        vm.OnBackspace();
                    } else {
                        char ch = KeyCodeToChar(ev.code, shiftHeld);
                        if (ch != 0) vm.OnCharInput(ch);
                    }
                }
            }
        } else {
            usleep(50000);
        }
    }

    if (kbdFd >= 0) {
        if (grabbed) ioctl(kbdFd, EVIOCGRAB, 0);
        close(kbdFd);
    }
    return 0;
}
