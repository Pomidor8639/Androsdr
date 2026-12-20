#include <gui/widgets/frequency_select.h>
#include <config.h>
#include <gui/style.h>
#include <gui/gui.h>
#include <backend.h>
#include <utils/hrfreq.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <algorithm>

#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include <imgui/imgui_internal.h>

bool isInArea(ImVec2 val, ImVec2 min, ImVec2 max) {
    return val.x >= min.x && val.x < max.x && val.y >= min.y && val.y < max.y;
}

FrequencySelect::FrequencySelect() {
}

void FrequencySelect::init() {
    for (int i = 0; i < 12; i++) {
        digits[i] = 0;
    }
}

void FrequencySelect::onPosChange() {
    ImVec2 digitSz = ImGui::CalcTextSize("0");
    ImVec2 commaSz = ImGui::CalcTextSize(".");
    int digitHeight = digitSz.y;
    int digitWidth = digitSz.x;
    int commaOffset = 0;
    for (int i = 0; i < 12; i++) {
        digitTopMins[i] = ImVec2(widgetPos.x + (i * digitWidth) + commaOffset, widgetPos.y);
        digitBottomMins[i] = ImVec2(widgetPos.x + (i * digitWidth) + commaOffset, widgetPos.y + (digitHeight / 2));

        digitTopMaxs[i] = ImVec2(widgetPos.x + (i * digitWidth) + commaOffset + digitWidth, widgetPos.y + (digitHeight / 2));
        digitBottomMaxs[i] = ImVec2(widgetPos.x + (i * digitWidth) + commaOffset + digitWidth, widgetPos.y + digitHeight);

        if ((i + 1) % 3 == 0 && i < 11) {
            commaOffset += commaSz.x;
        }
    }
}

void FrequencySelect::incrementDigit(int i) {
    if (i < 0) {
        return;
    }
    if (digits[i] < 9) {
        digits[i]++;
    }
    else {
        digits[i] = 0;
        incrementDigit(i - 1);
    }
    frequencyChanged = true;
}

void FrequencySelect::decrementDigit(int i) {
    if (i < 0) {
        return;
    }
    if (digits[i] > 0) {
        digits[i]--;
    }
    else {
        if (i == 0) { return; }

        // Check if there are non zero digits afterwards
        bool otherNoneZero = false;
        for (int j = i - 1; j >= 0; j--) {
            if (digits[j] > 0) {
                otherNoneZero = true;
                break;
            }
        }
        if (!otherNoneZero) { return; }

        digits[i] = 9;
        decrementDigit(i - 1);
    }
    frequencyChanged = true;
}

void FrequencySelect::moveCursorToDigit(int i) {
    double xpos, ypos;
    backend::getMouseScreenPos(xpos, ypos);
    double nxpos = (digitTopMaxs[i].x + digitTopMins[i].x) / 2.0;
    backend::setMouseScreenPos(nxpos, ypos);
}

void FrequencySelect::drawTouchKeypad() {
#ifdef __ANDROID__
    if (openKeypadRequested) {
        ImGui::OpenPopup("Frequency##sdrpp_freq_keypad");
        openKeypadRequested = false;
        keypadOpen = true;
        // Start with empty input so user can type fresh immediately
        inputBuf[0] = '\0';
    }

    ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    float popupW = std::clamp<float>(displaySize.x * 0.90f, 260.0f * style::uiScale, 360.0f * style::uiScale);
    ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5f, displaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(popupW, 0.0f), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::BeginPopupModal("Frequency##sdrpp_freq_keypad", &keypadOpen, flags)) {
        float availW = ImGui::GetContentRegionAvail().x;
        float spacing = ImGui::GetStyle().ItemSpacing.x;
        float btnH = 42.0f * style::uiScale;

        // Current frequency readout
        std::string curStr = hrfreq::toString(frequency) + " Hz";
        ImGui::TextDisabled("Current: %s", curStr.c_str());

        // Large entry display box
        ImGui::PushFont(style::bigFont);
        ImVec2 boxSize(availW, ImGui::GetTextLineHeight() + (12.0f * style::uiScale));
        ImVec2 pMin = ImGui::GetCursorScreenPos();
        ImVec2 pMax(pMin.x + boxSize.x, pMin.y + boxSize.y);
        ImGui::GetWindowDrawList()->AddRectFilled(pMin, pMax, ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f * style::uiScale);
        ImGui::GetWindowDrawList()->AddRect(pMin, pMax, ImGui::GetColorU32(ImGuiCol_Border), 4.0f * style::uiScale, 0, style::uiScale);
        const char* shown = (inputBuf[0] != '\0') ? inputBuf : "0";
        ImVec2 txtSz = ImGui::CalcTextSize(shown);
        float tx = std::max<float>(pMin.x + (8.0f * style::uiScale), pMax.x - txtSz.x - (10.0f * style::uiScale));
        float ty = pMin.y + ((boxSize.y - txtSz.y) * 0.5f);
        ImGui::GetWindowDrawList()->AddText(ImVec2(tx, ty), ImGui::GetColorU32(inputBuf[0] != '\0' ? ImGuiCol_Text : ImGuiCol_TextDisabled), shown);
        ImGui::Dummy(boxSize);
        ImGui::PopFont();

        ImGui::Spacing();

        auto applyUnit = [&](double mult) {
            if (inputBuf[0] != '\0') {
                double val = atof(inputBuf) * mult;
                if (val >= 0.0) {
                    int64_t newFreq = (int64_t)llround(val);
                    if (limitFreq) {
                        newFreq = std::clamp<int64_t>(newFreq, (int64_t)minFreq, (int64_t)maxFreq);
                    }
                    setFrequency(newFreq);
                    frequencyChanged = true;
                }
            }
            keypadOpen = false;
            ImGui::CloseCurrentPopup();
        };

        auto appendChar = [&](char c) {
            size_t len = strlen(inputBuf);
            if (len >= 18) { return; }
            if (c == '.' && strchr(inputBuf, '.') != NULL) { return; }
            inputBuf[len] = c;
            inputBuf[len + 1] = '\0';
        };

        // Unit multiplier row (quick enter: e.g. "100.5" + "MHz")
        float unitW = (availW - (spacing * 3.0f)) / 4.0f;
        float unitH = 34.0f * style::uiScale;
        if (ImGui::Button("Hz", ImVec2(unitW, unitH))) { applyUnit(1.0); }
        ImGui::SameLine();
        if (ImGui::Button("kHz", ImVec2(unitW, unitH))) { applyUnit(1e3); }
        ImGui::SameLine();
        if (ImGui::Button("MHz", ImVec2(unitW, unitH))) { applyUnit(1e6); }
        ImGui::SameLine();
        if (ImGui::Button("GHz", ImVec2(unitW, unitH))) { applyUnit(1e9); }

        ImGui::Spacing();

        // 3x4 digit keypad
        float keyW = (availW - (spacing * 2.0f)) / 3.0f;
        const char* rows[4][3] = {
            { "7", "8", "9" },
            { "4", "5", "6" },
            { "1", "2", "3" },
            { ".", "0", "DEL" }
        };
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 3; c++) {
                if (c > 0) { ImGui::SameLine(); }
                const char* label = rows[r][c];
                if (ImGui::Button(label, ImVec2(keyW, btnH))) {
                    if (strcmp(label, "DEL") == 0) {
                        size_t len = strlen(inputBuf);
                        if (len > 0) { inputBuf[len - 1] = '\0'; }
                    }
                    else {
                        appendChar(label[0]);
                    }
                }
            }
        }

        ImGui::Spacing();

        // Utility row: Paste / Clear / Cancel / Set (defaults to Hz or MHz if decimal)
        float utilW = (availW - (spacing * 3.0f)) / 4.0f;
        float utilH = 34.0f * style::uiScale;
        if (ImGui::Button("Paste", ImVec2(utilW, utilH))) {
            const char* clip = ImGui::GetClipboardText();
            if (clip && clip[0] != '\0') {
                double newFreq;
                if (hrfreq::fromString(clip, newFreq)) {
                    setFrequency((int64_t)llround(fabs(newFreq)));
                    frequencyChanged = true;
                    keypadOpen = false;
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear", ImVec2(utilW, utilH))) {
            inputBuf[0] = '\0';
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(utilW, utilH))) {
            keypadOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("OK", ImVec2(utilW, utilH))) {
            // Intuitive default: if user typed a decimal (e.g. 100.5) assume MHz, else Hz
            applyUnit((strchr(inputBuf, '.') != NULL) ? 1e6 : 1.0);
        }

        ImGui::EndPopup();
    }
    else {
        keypadOpen = false;
    }
#endif
}

void FrequencySelect::draw() {
#ifdef __ANDROID__
    auto window = ImGui::GetCurrentWindow();
    ImU32 disabledColor = ImGui::GetColorU32(ImGuiCol_Text, 0.32f);
    ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    ImU32 bgCol = ImGui::GetColorU32(ImGuiCol_FrameBg, 0.65f);
    ImU32 borderCol = ImGui::GetColorU32(ImGuiCol_Border, 0.5f);

    // Format the exact same SDR++ 12-digit readout (XXX.XXX.XXX.XXX)
    ImGui::PushFont(style::bigFont);
    ImVec2 digitSz = ImGui::CalcTextSize("0");
    ImVec2 commaSz = ImGui::CalcTextSize(".");
    float padX = 6.0f * style::uiScale;
    float padY = 3.0f * style::uiScale;
    float totalTextW = (12.0f * digitSz.x) + (3.0f * commaSz.x);
    ImVec2 boxSize(totalTextW + (padX * 2.0f), digitSz.y + (padY * 2.0f));

    ImVec2 minPos = ImGui::GetCursorScreenPos();
    ImVec2 maxPos(minPos.x + boxSize.x, minPos.y + boxSize.y);

    // Draw clean touchable pill box around the SDR++ digits
    window->DrawList->AddRectFilled(minPos, maxPos, bgCol, 4.0f * style::uiScale);
    window->DrawList->AddRect(minPos, maxPos, borderCol, 4.0f * style::uiScale, 0, style::uiScale);

    float drawX = minPos.x + padX;
    float drawY = minPos.y + padY;
    bool zeros = true;
    for (int i = 0; i < 12; i++) {
        if (digits[i] != 0) { zeros = false; }
        sprintf(buf, "%d", digits[i]);
        window->DrawList->AddText(ImVec2(drawX, drawY), zeros ? disabledColor : textColor, buf);
        drawX += digitSz.x;
        if ((i + 1) % 3 == 0 && i < 11) {
            window->DrawList->AddText(ImVec2(drawX, drawY), zeros ? disabledColor : textColor, ".");
            drawX += commaSz.x;
        }
    }

    ImGui::PopFont();

    // Invisible button covers the whole readout cleanly — zero hover/half-digit hacks
    ImGui::InvisibleButton("##sdrpp_freq_tap_btn", boxSize);
    if (ImGui::IsItemClicked() && !keypadOpen) {
        openKeypadRequested = true;
    }

    digitHovered = false;
    drawTouchKeypad();

    uint64_t freq = 0;
    for (int i = 0; i < 12; i++) {
        freq += (uint64_t)digits[i] * (uint64_t)llround(pow(10.0, 11 - i));
    }

    uint64_t orig = freq;
    freq = std::clamp<uint64_t>(freq, minFreq, maxFreq);
    if (freq != orig && limitFreq) {
        setFrequency(freq);
    }
    else {
        frequency = orig;
    }
    return;
#else
    auto window = ImGui::GetCurrentWindow();
    auto io = ImGui::GetIO();
    widgetPos = ImGui::GetWindowContentRegionMin();
    ImVec2 cursorPos = ImGui::GetCursorPos();
    widgetPos.x += window->Pos.x + cursorPos.x;
    ImGui::PushFont(style::bigFont);
    ImVec2 digitSz = ImGui::CalcTextSize("0");
    ImVec2 commaSz = ImGui::CalcTextSize(".");
    widgetPos.y = window->Pos.y + cursorPos.y - ((digitSz.y / 2.0f) - ceilf(15 * style::uiScale) - 5);

    if (widgetPos.x != lastWidgetPos.x || widgetPos.y != lastWidgetPos.y) {
        lastWidgetPos = widgetPos;
        onPosChange();
    }

    ImU32 disabledColor = ImGui::GetColorU32(ImGuiCol_Text, 0.3f);
    ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);

    
    int digitWidth = digitSz.x;
    int commaOffset = 0;
    float textOffset = 11.0f * style::uiScale;
    bool zeros = true;

    ImGui::ItemSize(ImRect(digitTopMins[0], ImVec2(digitBottomMaxs[11].x + 15, digitBottomMaxs[11].y)));

    for (int i = 0; i < 12; i++) {
        if (digits[i] != 0) {
            zeros = false;
        }
        sprintf(buf, "%d", digits[i]);
        window->DrawList->AddText(ImVec2(widgetPos.x + (i * digitWidth) + commaOffset, widgetPos.y),
                                  zeros ? disabledColor : textColor, buf);
        if ((i + 1) % 3 == 0 && i < 11) {
            commaOffset += commaSz.x;
            window->DrawList->AddText(ImVec2(widgetPos.x + (i * digitWidth) + commaOffset + textOffset, widgetPos.y),
                                      zeros ? disabledColor : textColor, ".");
        }
    }

    if (!gui::mainWindow.lockWaterfallControls) {
        ImVec2 mousePos = ImGui::GetMousePos();
        bool leftClick = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        bool rightClick = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        int mw = io.MouseWheel;
        bool onDigit = false;
        bool hovered = false;

        for (int i = 0; i < 12; i++) {
            onDigit = false;
            if (isInArea(mousePos, digitTopMins[i], digitTopMaxs[i])) {
                window->DrawList->AddRectFilled(digitTopMins[i], digitTopMaxs[i], IM_COL32(255, 0, 0, 75));
                if (leftClick) {
                    incrementDigit(i);
                }
                onDigit = true;
            }
            if (isInArea(mousePos, digitBottomMins[i], digitBottomMaxs[i])) {
                window->DrawList->AddRectFilled(digitBottomMins[i], digitBottomMaxs[i], IM_COL32(0, 0, 255, 75));
                if (leftClick) {
                    decrementDigit(i);
                }
                onDigit = true;
            }
            if (onDigit) {
                hovered = true;
                if (rightClick || (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) {
                    for (int j = i; j < 12; j++) {
                        digits[j] = 0;
                    }

                    frequencyChanged = true;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
                    incrementDigit(i);
                }
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
                    decrementDigit(i);
                }
                if ((ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) && i > 0) {
                    moveCursorToDigit(i - 1);
                }
                if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && i < 11) {
                    moveCursorToDigit(i + 1);
                }

                auto chars = io.InputQueueCharacters;

                // For each keyboard characters, type it
                for (int j = 0; j < chars.Size; j++) {
                    if (chars[j] >= '0' && chars[j] <= '9') {
                        digits[i + j] = chars[j] - '0';
                        if ((i + j) < 11) { moveCursorToDigit(i + j + 1); }
                        frequencyChanged = true;
                    }
                }

                if (mw != 0) {
                    int count = abs(mw);
                    for (int j = 0; j < count; j++) {
                        mw > 0 ? incrementDigit(i) : decrementDigit(i);
                    }
                }
            }
        }
        digitHovered = hovered;

        if (isInArea(mousePos, digitTopMins[0], digitBottomMaxs[11])) {
            bool shortcutKey = io.ConfigMacOSXBehaviors ? (io.KeyMods == ImGuiKeyModFlags_Super) : (io.KeyMods == ImGuiKeyModFlags_Ctrl);
            bool ctrlOnly = (io.KeyMods == ImGuiKeyModFlags_Ctrl);
            bool shiftOnly = (io.KeyMods == ImGuiKeyModFlags_Shift);
            bool copy  = ((shortcutKey && ImGui::IsKeyPressed(ImGuiKey_C)) || (ctrlOnly  && ImGui::IsKeyPressed(ImGuiKey_Insert)));
            bool paste = ((shortcutKey && ImGui::IsKeyPressed(ImGuiKey_V)) || (shiftOnly && ImGui::IsKeyPressed(ImGuiKey_Insert)));
            if (copy) {
                // Convert the freqency to a string
                std::string freqStr = hrfreq::toString(frequency);

                // Write it to the clipboard
                ImGui::SetClipboardText(freqStr.c_str());
            }
            if (paste) {
                // Attempt to parse the clipboard as a number
                const char* clip = ImGui::GetClipboardText();

                // If the clipboard is not empty, attempt to parse it
                if (clip) {
                    double newFreq;
                    if (hrfreq::fromString(clip, newFreq)) {
                        setFrequency(abs(newFreq));
                        frequencyChanged = true;
                    }
                }
            }
        }
    }

    uint64_t freq = 0;
    for (int i = 0; i < 12; i++) {
        freq += digits[i] * pow(10, 11 - i);
    }

    uint64_t orig = freq;
    freq = std::clamp<uint64_t>(freq, minFreq, maxFreq);
    if (freq != orig && limitFreq) {
        setFrequency(freq);
    }
    else {
        frequency = orig;
    }

    ImGui::PopFont();

    ImGui::SetCursorPosX(digitBottomMaxs[11].x + (17.0f * style::uiScale));
#endif
}

void FrequencySelect::setFrequency(int64_t freq) {
    freq = std::max<int64_t>(0, freq);
    int i = 11;
    for (uint64_t f = freq; i >= 0; i--) {
        digits[i] = f % 10;
        f -= digits[i];
        f /= 10;
    }
    frequency = freq;
}