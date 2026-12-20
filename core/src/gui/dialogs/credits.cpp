#include <gui/dialogs/credits.h>
#include <imgui.h>
#include <gui/icons.h>
#include <gui/style.h>
#include <config.h>
#include <credits.h>
#include <version.h>
#include <algorithm>

namespace credits {
    ImFont* bigFont;
    ImVec2 imageSize(128.0f, 128.0f);

    void init() {
#ifdef __ANDROID__
        imageSize = ImVec2(64.0f * style::uiScale, 64.0f * style::uiScale);
#else
        imageSize = ImVec2(128.0f * style::uiScale, 128.0f * style::uiScale);
#endif
    }

    void show() {
#ifdef __ANDROID__
        ImVec2 dispSize = ImGui::GetIO().DisplaySize;
        ImVec2 maxSize(std::min<float>(dispSize.x * 0.90f, 420.0f * style::uiScale), std::min<float>(dispSize.y * 0.85f, 460.0f * style::uiScale));
        ImVec2 center = ImVec2(dispSize.x * 0.5f, dispSize.y * 0.5f);
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(maxSize, ImGuiCond_Always);
        ImGui::OpenPopup("Credits");
        if (ImGui::BeginPopupModal("Credits", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
            ImGui::Image(icons::LOGO, imageSize);
            ImGui::SameLine();
            ImGui::PushFont(style::hugeFont);
            ImGui::TextUnformatted("AndroSDR");
            ImGui::PopFont();
            ImGui::Separator();

            ImGui::TextWrapped("Based on SDR++ by Alexandre Rouma (ON5RYZ). Android touch UI & scaling adapted for AndroSDR.");
            ImGui::TextDisabled("AndroSDR v" VERSION_STR " (" __DATE__ ")");
            ImGui::Spacing();

            float childH = std::max<float>(80.0f, ImGui::GetContentRegionAvail().y - (36.0f * style::uiScale));
            if (ImGui::BeginChild("##credits_scroll", ImVec2(0, childH), false)) {
                ImGui::TextUnformatted("Contributors");
                for (int i = 0; i < sdrpp_credits::contributorCount; i++) {
                    ImGui::BulletText("%s", sdrpp_credits::contributors[i]);
                }
                ImGui::Spacing();
                ImGui::TextUnformatted("Libraries");
                for (int i = 0; i < sdrpp_credits::libraryCount; i++) {
                    ImGui::BulletText("%s", sdrpp_credits::libraries[i]);
                }
                ImGui::Spacing();
                ImGui::TextUnformatted("Hardware Donators");
                for (int i = 0; i < sdrpp_credits::hardwareDonatorCount; i++) {
                    ImGui::BulletText("%s", sdrpp_credits::hardwareDonators[i]);
                }
                ImGui::Spacing();
                ImGui::TextUnformatted("Patrons");
                for (int i = 0; i < sdrpp_credits::patronCount; i++) {
                    ImGui::BulletText("%s", sdrpp_credits::patrons[i]);
                }
            }
            ImGui::EndChild();

            if (ImGui::Button("Close", ImVec2(-1, 30.0f * style::uiScale))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
#else
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 20.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImVec2 dispSize = ImGui::GetIO().DisplaySize;
        ImVec2 center = ImVec2(dispSize.x / 2.0f, dispSize.y / 2.0f);
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::OpenPopup("Credits");
        ImGui::BeginPopupModal("Credits", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove);

        ImGui::PushFont(style::hugeFont);
        ImGui::TextUnformatted("AndroSDR          ");
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::Image(icons::LOGO, imageSize);
        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::Spacing();

        ImGui::TextUnformatted("This software is brought to you by Alexandre Rouma (ON5RYZ) with the help of\n\n");

        ImGui::Columns(4, "CreditColumns", true);

        ImGui::TextUnformatted("Contributors");
        for (int i = 0; i < sdrpp_credits::contributorCount; i++) {
            ImGui::BulletText("%s", sdrpp_credits::contributors[i]);
        }

        ImGui::NextColumn();
        ImGui::TextUnformatted("Libraries");
        for (int i = 0; i < sdrpp_credits::libraryCount; i++) {
            ImGui::BulletText("%s", sdrpp_credits::libraries[i]);
        }

        ImGui::NextColumn();
        ImGui::TextUnformatted("Hardware Donators");
        for (int i = 0; i < sdrpp_credits::hardwareDonatorCount; i++) {
            ImGui::BulletText("%s", sdrpp_credits::hardwareDonators[i]);
        }

        ImGui::NextColumn();
        ImGui::TextUnformatted("Patrons");
        for (int i = 0; i < sdrpp_credits::patronCount; i++) {
            ImGui::BulletText("%s", sdrpp_credits::patrons[i]);
        }

        ImGui::Columns(1, "CreditColumnsEnd", true);

        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::Spacing();
        ImGui::TextUnformatted("AndroSDR v" VERSION_STR " (Built at " __TIME__ ", " __DATE__ ")");

        ImGui::EndPopup();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
#endif
    }
}