#include <gui/widgets/volume_meter.h>
#include <algorithm>
#include <gui/style.h>

#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include <imgui/imgui_internal.h>

namespace ImGui {
    void SNRMeter(float val, const ImVec2& size_arg = ImVec2(0, 0)) {
        ImGuiWindow* window = GetCurrentWindow();
        ImGuiStyle& style = GImGui->Style;

        ImVec2 min = window->DC.CursorPos;
#ifdef __ANDROID__
        float defaultH = (17.0f * style::uiScale) + ImGui::GetTextLineHeight();
        ImVec2 size = CalcItemSize(size_arg, CalcItemWidth(), defaultH);
#else
        ImVec2 size = CalcItemSize(size_arg, CalcItemWidth(), 26);
#endif
        ImRect bb(min, min + size);

        ImU32 text = ImGui::GetColorU32(ImGuiCol_Text);

        ItemSize(size, style.FramePadding.y);
        if (!ItemAdd(bb, 0)) {
            return;
        }

        val = std::clamp<float>(val, 0, 100);
        float ratio = size.x / 90;
        float it = size.x / 9;
        char buf[32];

        window->DrawList->AddRectFilled(min + ImVec2(0, 1), min + ImVec2(roundf((float)val * ratio), 10 * style::uiScale), IM_COL32(0, 136, 255, 255));
        window->DrawList->AddLine(min, min + ImVec2(0, (10.0f * style::uiScale) - 1), text, style::uiScale);
        window->DrawList->AddLine(min + ImVec2(0, (10.0f * style::uiScale) - 1), min + ImVec2(size.x + 1, (10.0f * style::uiScale) - 1), text, style::uiScale);

#ifdef __ANDROID__
        float minLabelW = ImGui::CalcTextSize("80").x;
        int labelStep = (it < minLabelW * 1.35f) ? 2 : 1;
        for (int i = 0; i < 10; i++) {
            float x = roundf((float)i * it);
            bool major = (i % labelStep == 0);
            float tickH = major ? 15.0f : 12.5f;
            window->DrawList->AddLine(min + ImVec2(x, (10.0f * style::uiScale) - 1), min + ImVec2(x, (tickH * style::uiScale) - 1), text, style::uiScale);
            if (major) {
                sprintf(buf, "%d", i * 10);
                ImVec2 sz = ImGui::CalcTextSize(buf);
                float tx = std::clamp<float>(x - (sz.x * 0.5f), 0.0f, size.x - sz.x);
                window->DrawList->AddText(min + ImVec2(roundf(tx), 16.0f * style::uiScale), text, buf);
            }
        }
#else
        for (int i = 0; i < 10; i++) {
            window->DrawList->AddLine(min + ImVec2(roundf((float)i * it), (10.0f * style::uiScale) - 1), min + ImVec2(roundf((float)i * it), (15.0f * style::uiScale) - 1), text, style::uiScale);
            sprintf(buf, "%d", i * 10);
            ImVec2 sz = ImGui::CalcTextSize(buf);
            window->DrawList->AddText(min + ImVec2(roundf(((float)i * it) - (sz.x / 2.0)) + 1, 16.0f * style::uiScale), text, buf);
        }
#endif
    }
}