#include "view/ZeroManagerView.h"
#include "view/UiTheme.h"
#include "model/AppManagerModel.h"
#include "model/I18n.h"

#include <sstream>

namespace zeromanager::ui {

ZeroManagerView::ZeroManagerView(MainViewModel& vm)
    : vm_(vm) {}

#ifdef ZEROMANAGER_USE_LVGL

const lv_font_t* ZeroManagerView::ActiveFont() const {
    if (vm_.GetLanguage() == Language::ZH && cjkFont_ != nullptr) {
        return cjkFont_;
    }
    return asciiFont_ ? asciiFont_ : LV_FONT_DEFAULT;
}

void ZeroManagerView::Create(lv_obj_t* parent, const lv_font_t* asciiFont, const lv_font_t* cjkFont) {
    asciiFont_ = asciiFont;
    cjkFont_ = cjkFont;

    root_ = lv_obj_create(parent);
    lv_obj_set_size(root_, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(root_, lv_color_hex(kBgColor), 0);
    lv_obj_set_style_border_width(root_, 0, 0);
    lv_obj_set_style_pad_all(root_, 0, 0);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    // Top Bar (22px)
    topBar_ = lv_obj_create(root_);
    lv_obj_set_size(topBar_, kScreenWidth, kTopBarHeight);
    lv_obj_set_pos(topBar_, 0, 0);
    lv_obj_set_style_bg_color(topBar_, lv_color_hex(kBarColor), 0);
    lv_obj_set_style_border_width(topBar_, 0, 0);
    lv_obj_set_style_radius(topBar_, 0, 0);
    lv_obj_set_style_pad_hor(topBar_, kHorizontalPad, 0);
    lv_obj_clear_flag(topBar_, LV_OBJ_FLAG_SCROLLABLE);

    topLeftLabel_ = lv_label_create(topBar_);
    lv_obj_set_style_text_color(topLeftLabel_, lv_color_hex(kTextPrimary), 0);
    lv_obj_align(topLeftLabel_, LV_ALIGN_LEFT_MID, 0, 0);

    topRightLabel_ = lv_label_create(topBar_);
    lv_obj_set_style_text_color(topRightLabel_, lv_color_hex(kTextSecondary), 0);
    lv_obj_align(topRightLabel_, LV_ALIGN_RIGHT_MID, 0, 0);

    // Content Area (126px)
    content_ = lv_obj_create(root_);
    lv_obj_set_size(content_, kScreenWidth, kContentHeight);
    lv_obj_set_pos(content_, 0, kTopBarHeight);
    lv_obj_set_style_bg_opa(content_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(content_, 0, 0);
    lv_obj_set_style_pad_all(content_, 0, 0);
    lv_obj_clear_flag(content_, LV_OBJ_FLAG_SCROLLABLE);

    // Hint Bar (22px)
    hintBar_ = lv_obj_create(root_);
    lv_obj_set_size(hintBar_, kScreenWidth, kHintBarHeight);
    lv_obj_set_pos(hintBar_, 0, kTopBarHeight + kContentHeight);
    lv_obj_set_style_bg_color(hintBar_, lv_color_hex(kBarColor), 0);
    lv_obj_set_style_border_width(hintBar_, 0, 0);
    lv_obj_set_style_radius(hintBar_, 0, 0);
    lv_obj_set_style_pad_hor(hintBar_, kHorizontalPad, 0);
    lv_obj_clear_flag(hintBar_, LV_OBJ_FLAG_SCROLLABLE);

    hintLabel_ = lv_label_create(hintBar_);
    lv_obj_set_style_text_color(hintLabel_, lv_color_hex(kAccentColor), 0);
    lv_obj_align(hintLabel_, LV_ALIGN_LEFT_MID, 0, 0);

    Render();
}

void ZeroManagerView::RenderListRow(
    int rowSlot,
    const std::string& left,
    const std::string& right,
    bool selected,
    uint32_t rightColor
) {
    lv_obj_t* row = lv_obj_create(content_);
    lv_obj_set_size(row, kScreenWidth - 4, kRowHeight);
    lv_obj_set_pos(row, 2, 2 + rowSlot * (kRowHeight + 1));
    lv_obj_set_style_bg_color(row, lv_color_hex(selected ? kRowFocusColor : kBgColor), 0);
    lv_obj_set_style_border_width(row, selected ? 1 : 0, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(kAccentColor), 0);
    lv_obj_set_style_radius(row, 4, 0);
    lv_obj_set_style_pad_hor(row, 6, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* l = lv_label_create(row);
    lv_obj_set_style_text_font(l, ActiveFont(), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(kTextPrimary), 0);
    lv_label_set_text(l, (selected ? "> " + left : "  " + left).c_str());
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);

    if (!right.empty()) {
        lv_obj_t* r = lv_label_create(row);
        lv_obj_set_style_text_font(r, ActiveFont(), 0);
        lv_obj_set_style_text_color(r, lv_color_hex(rightColor), 0);
        lv_label_set_text(r, right.c_str());
        lv_obj_align(r, LV_ALIGN_RIGHT_MID, 0, 0);
    }
}

void ZeroManagerView::RenderTopBar() {
    const lv_font_t* font = ActiveFont();
    lv_obj_set_style_text_font(topLeftLabel_, font, 0);
    lv_obj_set_style_text_font(topRightLabel_, font, 0);

    switch (vm_.GetScreen()) {
        case ScreenId::Home:
            lv_label_set_text(topLeftLabel_, I18n::Tr(StrKey::AppTitle));
            lv_label_set_text(topRightLabel_, "v1.0.0");
            break;
        case ScreenId::Apps: {
            std::string title = std::string(I18n::Tr(StrKey::MenuApps)) +
                " (" + std::to_string(vm_.GetFilteredApps().size()) + ")";
            lv_label_set_text(topLeftLabel_, title.c_str());
            lv_label_set_text(topRightLabel_, vm_.IsSearchActive() ? ("/" + vm_.GetSearchQuery()).c_str() : "");
            break;
        }
        case ScreenId::Fix: {
            const size_t issues = vm_.GetBrokenPackages().size() + vm_.GetOrphanIcons().size();
            lv_label_set_text(topLeftLabel_, I18n::Tr(StrKey::MenuFix));
            lv_label_set_text(topRightLabel_, (std::to_string(issues) + " issues").c_str());
            break;
        }
        case ScreenId::Storage: {
            const uint64_t cacheMB = vm_.GetAptCacheBytes() / (1024ULL * 1024ULL);
            lv_label_set_text(topLeftLabel_, I18n::Tr(StrKey::MenuStorage));
            lv_label_set_text(topRightLabel_, (std::to_string(cacheMB) + " MB cache").c_str());
            break;
        }
        case ScreenId::Status:
            lv_label_set_text(topLeftLabel_, I18n::Tr(StrKey::MenuStatus));
            lv_label_set_text(topRightLabel_, vm_.GetSystemStatus().FormatUptime().c_str());
            break;
    }
}

void ZeroManagerView::RenderContent() {
    lv_obj_clean(content_);
    const int cursor = vm_.GetCursor();

    if (vm_.GetScreen() == ScreenId::Home) {
        const std::pair<StrKey, std::string> items[] = {
            {StrKey::MenuApps, I18n::Tr(StrKey::MenuAppsDesc)},
            {StrKey::MenuFix, I18n::Tr(StrKey::MenuFixDesc)},
            {StrKey::MenuStorage, I18n::Tr(StrKey::MenuStorageDesc)},
            {StrKey::MenuStatus, I18n::Tr(StrKey::MenuStatusDesc)},
            {StrKey::MenuLanguage, "EN / 中文"}
        };
        const int count = 5;
        const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
        for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
            const int idx = start + slot;
            RenderListRow(slot, I18n::Tr(items[idx].first), items[idx].second, idx == cursor, kTextSecondary);
        }
    } else if (vm_.GetScreen() == ScreenId::Apps) {
        const auto& apps = vm_.GetFilteredApps();
        const int count = static_cast<int>(apps.size());
        const int start = (cursor >= kVisibleListRows) ? (cursor - kVisibleListRows + 1) : 0;
        for (int slot = 0; slot < kVisibleListRows && (start + slot) < count; ++slot) {
            const int idx = start + slot;
            const auto& app = apps[static_cast<size_t>(idx)];
            std::string right = app.protectedPkg ? "[LOCK]" : AppManagerModel::FormatSizeKB(app.installedSizeKB);
            uint32_t col = app.protectedPkg ? kWarningColor : (app.brokenPkg ? kDangerColor : kTextSecondary);
            RenderListRow(slot, app.name, right, idx == cursor, col);
        }
    } else if (vm_.GetScreen() == ScreenId::Fix) {
        RenderListRow(0, I18n::Tr(StrKey::FixRepairDpkg), "apt -f", cursor == 0, kTextSecondary);
        RenderListRow(1, I18n::Tr(StrKey::FixBrokenPkgs), std::to_string(vm_.GetBrokenPackages().size()), cursor == 1, kDangerColor);
        RenderListRow(2, I18n::Tr(StrKey::FixOrphanIcons), std::to_string(vm_.GetOrphanIcons().size()), cursor == 2, kWarningColor);
        RenderListRow(3, I18n::Tr(StrKey::FixReloadHome), "APPLaunch", cursor == 3, kTextSecondary);
    } else if (vm_.GetScreen() == ScreenId::Storage) {
        const uint64_t cacheMB = vm_.GetAptCacheBytes() / (1024ULL * 1024ULL);
        RenderListRow(0, I18n::Tr(StrKey::StorageAptCache), std::to_string(cacheMB) + " MB", cursor == 0, kTextSecondary);
        RenderListRow(1, I18n::Tr(StrKey::StorageUnusedDeps), "autoremove", cursor == 1, kTextSecondary);
        RenderListRow(2, I18n::Tr(StrKey::StorageTempLogs), "clean", cursor == 2, kTextSecondary);
    } else if (vm_.GetScreen() == ScreenId::Status) {
        const auto& st = vm_.GetSystemStatus();
        std::ostringstream l1, l2, l3, l4;
        l1 << "Temp: " << static_cast<int>(st.cpuTempC) << " C";
        l2 << "RAM: " << st.memUsedMB << " / " << st.memTotalMB << " MB";
        l3 << "Disk: " << st.diskUsedMB << " / " << st.diskTotalMB << " MB";
        l4 << "Broken: " << vm_.GetBrokenPackages().size();
        RenderListRow(0, l1.str(), "", false, kTextSecondary);
        RenderListRow(1, l2.str(), "", false, kTextSecondary);
        RenderListRow(2, l3.str(), "", false, kTextSecondary);
        RenderListRow(3, l4.str(), st.ipAddress, false, kTextSecondary);
    }
}

void ZeroManagerView::RenderHintBar() {
    lv_obj_set_style_text_font(hintLabel_, ActiveFont(), 0);
    std::string hint;
    if (vm_.GetModal() == ModalType::Progress || vm_.GetModal() == ModalType::Result) {
        hint = std::string(I18n::Tr(StrKey::HintShowLog)) + "   " + I18n::Tr(StrKey::HintConfirm);
    } else if (vm_.GetModal() != ModalType::None) {
        hint = std::string(I18n::Tr(StrKey::HintConfirm)) + "   " + I18n::Tr(StrKey::HintCancel);
    } else if (vm_.GetScreen() == ScreenId::Home) {
        hint = std::string(I18n::Tr(StrKey::HintOpen)) + "   " + I18n::Tr(StrKey::HintExit);
    } else if (vm_.GetScreen() == ScreenId::Apps) {
        hint = std::string(I18n::Tr(StrKey::HintActions)) + "  " + I18n::Tr(StrKey::HintSearch) + "  " + I18n::Tr(StrKey::HintBack);
    } else if (vm_.GetScreen() == ScreenId::Status) {
        hint = std::string(I18n::Tr(StrKey::HintRefresh)) + "   " + I18n::Tr(StrKey::HintBack);
    } else {
        hint = std::string(I18n::Tr(StrKey::HintOpen)) + "   " + I18n::Tr(StrKey::HintBack);
    }
    lv_label_set_text(hintLabel_, hint.c_str());
}

void ZeroManagerView::RenderModal() {
    if (modalOverlay_) {
        lv_obj_del(modalOverlay_);
        modalOverlay_ = nullptr;
    }
    const ModalType modal = vm_.GetModal();
    if (modal == ModalType::None) {
        return;
    }

    modalOverlay_ = lv_obj_create(root_);
    lv_obj_set_size(modalOverlay_, kScreenWidth - 28, kContentHeight - 10);
    lv_obj_align(modalOverlay_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(modalOverlay_, lv_color_hex(kBarColor), 0);
    lv_obj_set_style_border_width(modalOverlay_, 1, 0);
    lv_obj_set_style_border_color(modalOverlay_, lv_color_hex(kAccentColor), 0);
    lv_obj_set_style_radius(modalOverlay_, 6, 0);
    lv_obj_set_style_pad_all(modalOverlay_, 8, 0);
    lv_obj_clear_flag(modalOverlay_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lbl = lv_label_create(modalOverlay_);
    lv_obj_set_style_text_font(lbl, ActiveFont(), 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(kTextPrimary), 0);

    std::ostringstream text;
    if (modal == ModalType::AppActions) {
        const auto& acts = vm_.GetAppActions();
        for (size_t i = 0; i < acts.size(); ++i) {
            text << (static_cast<int>(i) == vm_.GetModalCursor() ? "> " : "  ") << acts[i].label << "\n";
        }
    } else if (modal == ModalType::Confirm) {
        text << vm_.GetConfirmTitle() << "\n"
             << vm_.GetConfirmMessage() << "\n\n"
             << (vm_.GetModalCursor() == 0 ? "[> Cancel]   [OK]" : "[Cancel]   [> OK]");
    } else {
        const TaskState task = vm_.GetTaskSnapshot();
        text << task.title << " (" << task.progressPercent << "%)\n"
             << task.statusLine;
        if (!task.errorHint.empty()) {
            text << "\n" << task.errorHint;
        }
    }

    lv_label_set_text(lbl, text.str().c_str());
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 0, 0);
}

void ZeroManagerView::Render() {
    if (!root_) return;
    RenderTopBar();
    RenderContent();
    RenderHintBar();
    RenderModal();
}

void ZeroManagerView::HandleKey(uint32_t lvKey) {
    switch (lvKey) {
        case LV_KEY_UP:
        case LV_KEY_LEFT:
            vm_.MoveSelection(-1);
            break;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            vm_.MoveSelection(1);
            break;
        case LV_KEY_ENTER:
            vm_.OnEnter();
            break;
        case LV_KEY_NEXT:
            vm_.OnTab();
            break;
        case LV_KEY_ESC:
            vm_.OnBack();
            break;
        case LV_KEY_BACKSPACE:
            vm_.OnBackspace();
            break;
        default:
            if (lvKey >= 32 && lvKey <= 126) {
                vm_.OnCharInput(static_cast<char>(lvKey));
            }
            break;
    }
    Render();
}

#endif // ZEROMANAGER_USE_LVGL

} // namespace zeromanager::ui
