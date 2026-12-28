#pragma once

#include "viewmodel/MainViewModel.h"

#ifdef ZEROMANAGER_USE_LVGL
#include "lvgl.h"
#endif

namespace zeromanager::ui {

/**
 * Lightweight 320x170 LVGL renderer bound to MainViewModel.
 * Compiles as a stub when ZEROMANAGER_USE_LVGL is not defined so unit tests
 * can run without LVGL headers.
 */
class ZeroManagerView {
public:
    explicit ZeroManagerView(MainViewModel& vm);

#ifdef ZEROMANAGER_USE_LVGL
    void Create(lv_obj_t* parent, const lv_font_t* asciiFont, const lv_font_t* cjkFont = nullptr);
    void Render();
    void HandleKey(uint32_t lvKey);
    lv_obj_t* Root() const { return root_; }
#else
    void Render() {}
    void HandleKey(uint32_t) {}
#endif

private:
    MainViewModel& vm_;

#ifdef ZEROMANAGER_USE_LVGL
    const lv_font_t* ActiveFont() const;
    void RenderTopBar();
    void RenderContent();
    void RenderHintBar();
    void RenderModal();
    void RenderListRow(int index, const std::string& left, const std::string& right, bool selected, uint32_t rightColor);

    lv_obj_t* root_ = nullptr;
    lv_obj_t* topBar_ = nullptr;
    lv_obj_t* topLeftLabel_ = nullptr;
    lv_obj_t* topRightLabel_ = nullptr;
    lv_obj_t* content_ = nullptr;
    lv_obj_t* hintBar_ = nullptr;
    lv_obj_t* hintLabel_ = nullptr;
    lv_obj_t* modalOverlay_ = nullptr;

    const lv_font_t* asciiFont_ = nullptr;
    const lv_font_t* cjkFont_ = nullptr;
#endif
};

} // namespace zeromanager::ui
