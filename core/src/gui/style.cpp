#include <gui/style.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <config.h>
#include <utils/flog.h>
#include <filesystem>

namespace style {
    ImFont* baseFont;
    ImFont* bigFont;
    ImFont* hugeFont;
    ImVector<ImWchar> baseRanges;
    ImVector<ImWchar> bigRanges;
    ImVector<ImWchar> hugeRanges;

#ifndef __ANDROID__
    float uiScale = 1.0f;
#else
    float uiScale = 3.0f;
#endif

    bool loadFonts(std::string resDir) {
        ImFontAtlas* fonts = ImGui::GetIO().Fonts;
        if (!std::filesystem::is_directory(resDir)) {
            flog::error("Invalid resource directory: {0}", resDir);
            return false;
        }

        // Create base font range
        baseRanges.clear();
        ImFontGlyphRangesBuilder baseBuilder;
        baseBuilder.AddRanges(fonts->GetGlyphRangesDefault());
        baseBuilder.AddRanges(fonts->GetGlyphRangesCyrillic());
        baseBuilder.BuildRanges(&baseRanges);

        // Create big font range (digits, punctuation, and unit/step symbols)
        bigRanges.clear();
        ImFontGlyphRangesBuilder bigBuilder;
        const ImWchar bigRange[] = {
            ' ', ' ', '+', '+', '-', '/', '0', '9', ':', ':',
            'G', 'H', 'K', 'K', 'M', 'M', 'k', 'k', 'z', 'z', 0
        };
        bigBuilder.AddRanges(bigRange);
        bigBuilder.BuildRanges(&bigRanges);

        // Create huge font range
        hugeRanges.clear();
        ImFontGlyphRangesBuilder hugeBuilder;
        const ImWchar hugeRange[] = { 'A', 'A', 'D', 'D', 'R', 'R', 'S', 'S', 'd', 'd', 'n', 'n', 'o', 'o', 'r', 'r', '+', '+', ' ', ' ', 0 };
        hugeBuilder.AddRanges(hugeRange);
        hugeBuilder.BuildRanges(&hugeRanges);
        
        // Add bigger fonts for frequency select and title
#ifdef __ANDROID__
        baseFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 14.0f * uiScale, NULL, baseRanges.Data);
        bigFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 24.0f * uiScale, NULL, bigRanges.Data);
        hugeFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 52.0f * uiScale, NULL, hugeRanges.Data);
#else
        baseFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 16.0f * uiScale, NULL, baseRanges.Data);
        bigFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 45.0f * uiScale, NULL, bigRanges.Data);
        hugeFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 128.0f * uiScale, NULL, hugeRanges.Data);
#endif

        return true;
    }

    void applyTouchStyle() {
#ifdef __ANDROID__
        ImGuiStyle& st = ImGui::GetStyle();
        st.WindowPadding = ImVec2(8.0f * uiScale, 8.0f * uiScale);
        st.FramePadding = ImVec2(8.0f * uiScale, 5.5f * uiScale);
        st.ItemSpacing = ImVec2(6.0f * uiScale, 6.0f * uiScale);
        st.ItemInnerSpacing = ImVec2(5.0f * uiScale, 4.0f * uiScale);
        st.TouchExtraPadding = ImVec2(2.0f * uiScale, 2.0f * uiScale);
        st.IndentSpacing = 16.0f * uiScale;
        st.GrabMinSize = 14.0f * uiScale;
        st.ScrollbarSize = 9.0f * uiScale;

        st.WindowRounding = 0.0f;
        st.ChildRounding = 8.0f * uiScale;
        st.FrameRounding = 7.0f * uiScale;
        st.GrabRounding = 7.0f * uiScale;
        st.PopupRounding = 10.0f * uiScale;
        st.ScrollbarRounding = 6.0f * uiScale;
        st.TabRounding = 6.0f * uiScale;

        st.WindowBorderSize = 0.0f;
        st.ChildBorderSize = 1.0f;
        st.FrameBorderSize = 1.0f;
        st.PopupBorderSize = 1.0f;
#endif
    }

    void beginDisabled() {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
        auto& style = ImGui::GetStyle();
        ImVec4* colors = style.Colors;
        ImVec4 btnCol = colors[ImGuiCol_Button];
        ImVec4 frameCol = colors[ImGuiCol_FrameBg];
        ImVec4 textCol = colors[ImGuiCol_Text];
        btnCol.w = 0.15f;
        frameCol.w = 0.30f;
        textCol.w = 0.65f;
        ImGui::PushStyleColor(ImGuiCol_Button, btnCol);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, frameCol);
        ImGui::PushStyleColor(ImGuiCol_Text, textCol);
    }

    void endDisabled() {
        ImGui::PopItemFlag();
        ImGui::PopStyleColor(3);
    }
}

namespace ImGui {
    void LeftLabel(const char* text) {
        float vpos = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(vpos + GImGui->Style.FramePadding.y);
        ImGui::TextUnformatted(text);
        ImGui::SameLine();
        ImGui::SetCursorPosY(vpos);
    }

    void FillWidth() {
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    }
}
