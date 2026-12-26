#include <gui/widgets/volume_meter.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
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

        val = std::clamp<float>(val, 0.0f, 100.0f);
#ifdef __ANDROID__
        ImDrawList* dl = window->DrawList;
        char valBuf[24];
        snprintf(valBuf, sizeof(valBuf), "%.0f dB", val);
        ImVec2 valSz = ImGui::CalcTextSize(valBuf);
        ImVec2 hdrSz = ImGui::CalcTextSize("SNR");
        float barH = std::clamp<float>(10.0f * style::uiScale, 8.0f, 16.0f);
        float labelGap = 3.0f * style::uiScale;
        float topY = min.y + std::max<float>(0.0f, (size.y - (hdrSz.y + labelGap + barH)) * 0.5f);

        // Header: "SNR" left, numeric "XX dB" right
        ImU32 accentCol = ImGui::GetColorU32(ImGuiCol_SliderGrab);
        ImU32 mutedCol = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        ImU32 trackCol = ImGui::GetColorU32(ImGuiCol_MenuBarBg, 0.95f);
        ImU32 borderCol = ImGui::GetColorU32(ImGuiCol_Border, 0.85f);

        dl->AddText(ImVec2(min.x, topY), mutedCol, "SNR");
        ImU32 dbCol = (val >= 35.0f) ? IM_COL32(74, 222, 128, 255) : ((val >= 15.0f) ? accentCol : text);
        dl->AddText(ImVec2(min.x + std::max<float>(0.0f, size.x - valSz.x), topY), dbCol, valBuf);

        // Rounded track
        float barY = topY + hdrSz.y + labelGap;
        ImVec2 trMin(min.x, barY);
        ImVec2 trMax(min.x + size.x, barY + barH);
        float rad = barH * 0.5f;
        dl->AddRectFilled(trMin, trMax, trackCol, rad);

        // Segmented gradient bar (blue -> cyan -> green -> amber -> red)
        const int numSegs = 20;
        float segGap = std::max<float>(1.0f, 1.5f * style::uiScale);
        float pad = std::max<float>(1.5f, 2.0f * style::uiScale);
        float innerW = std::max<float>(0.0f, size.x - (pad * 2.0f));
        float segW = std::max<float>(1.0f, (innerW - (segGap * (numSegs - 1))) / (float)numSegs);
        float fillFrac = std::clamp<float>(val / 90.0f, 0.0f, 1.0f);
        int activeSegs = (int)ceilf(fillFrac * numSegs);
        if (val < 1.0f) { activeSegs = 0; }

        for (int i = 0; i < numSegs; i++) {
            float sx0 = trMin.x + pad + (i * (segW + segGap));
            float sx1 = sx0 + segW;
            float sy0 = trMin.y + pad;
            float sy1 = trMax.y - pad;
            float t = (float)i / (float)(numSegs - 1);
            ImU32 segCol;
            if (i < activeSegs) {
                if (t < 0.35f) {
                    segCol = IM_COL32(56, 189, 248, 255);      // cyan-blue
                }
                else if (t < 0.68f) {
                    segCol = IM_COL32(52, 211, 153, 255);      // emerald
                }
                else if (t < 0.85f) {
                    segCol = IM_COL32(251, 191, 36, 255);      // amber
                }
                else {
                    segCol = IM_COL32(248, 113, 113, 255);     // soft red
                }
            }
            else {
                segCol = IM_COL32(148, 163, 184, 34);
            }
            dl->AddRectFilled(ImVec2(sx0, sy0), ImVec2(sx1, sy1), segCol, std::max<float>(1.0f, (sy1 - sy0) * 0.35f));
        }

        dl->AddRect(trMin, trMax, borderCol, rad, 0, 1.0f);
#else
        float ratio = size.x / 90.0f;
        float barW = std::clamp<float>(roundf((float)val * ratio), 0.0f, size.x);
        float it = size.x / 9;
        char buf[32];

        window->DrawList->AddRectFilled(min + ImVec2(0, 1), min + ImVec2(barW, 10 * style::uiScale), IM_COL32(0, 136, 255, 255));
        window->DrawList->AddLine(min, min + ImVec2(0, (10.0f * style::uiScale) - 1), text, style::uiScale);
        window->DrawList->AddLine(min + ImVec2(0, (10.0f * style::uiScale) - 1), min + ImVec2(size.x, (10.0f * style::uiScale) - 1), text, style::uiScale);

        for (int i = 0; i < 10; i++) {
            window->DrawList->AddLine(min + ImVec2(roundf((float)i * it), (10.0f * style::uiScale) - 1), min + ImVec2(roundf((float)i * it), (15.0f * style::uiScale) - 1), text, style::uiScale);
            sprintf(buf, "%d", i * 10);
            ImVec2 sz = ImGui::CalcTextSize(buf);
            window->DrawList->AddText(min + ImVec2(roundf(((float)i * it) - (sz.x / 2.0)) + 1, 16.0f * style::uiScale), text, buf);
        }
#endif
    }
}