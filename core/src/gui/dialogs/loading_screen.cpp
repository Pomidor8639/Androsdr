#include <gui/dialogs/loading_screen.h>
#include <gui/main_window.h>
#include <imgui.h>
#include <gui/icons.h>
#include <gui/style.h>
#include <credits.h>
#include <gui/gui.h>
#include <backend.h>

namespace LoadingScreen {
    ImVec2 imageSize(128.0f, 128.0f);

    void init() {
#ifdef __ANDROID__
        imageSize = ImVec2(64.0f * style::uiScale, 64.0f * style::uiScale);
#else
        imageSize = ImVec2(128.0f * style::uiScale, 128.0f * style::uiScale);
#endif
    }

    void show(std::string msg) {
        backend::beginFrame();

        ImGui::Begin("Main", NULL, WINDOW_FLAGS);

#ifdef __ANDROID__
        ImVec2 disp = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * style::uiScale, 18.0f * style::uiScale));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.0f * style::uiScale);
        ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.02f, 0.04f, 0.07f, 0.85f));
        ImGui::OpenPopup("Credits");
        if (ImGui::BeginPopupModal("Credits", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove)) {
            ImGui::Image(icons::LOGO, imageSize);
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::PushFont(style::hugeFont);
            ImGui::TextUnformatted("AndroSDR");
            ImGui::PopFont();
            ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab), "%s", msg.c_str());
            ImGui::EndGroup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(1);
        ImGui::PopStyleVar(2);
#else
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 20.0f));
        ImGui::OpenPopup("Credits");
        ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::BeginPopupModal("Credits", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground);

        ImGui::PushFont(style::hugeFont);
        ImGui::TextUnformatted("AndroSDR  ");
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::Image(icons::LOGO, imageSize);

        ImVec2 origPos = ImGui::GetCursorPos();
        ImGui::SetCursorPosY(origPos.y + (16.0f * style::uiScale));
        ImGui::Text("%s", msg.c_str());
        ImGui::SetCursorPos(origPos);

        ImGui::EndPopup();
        ImGui::PopStyleVar(1);
        ImGui::PopStyleColor(1);
#endif

        ImGui::End();

        backend::render(false);
    }
}