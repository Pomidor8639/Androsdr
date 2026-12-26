#include <gui/widgets/frequency_select.h>
#include <config.h>
#include <gui/style.h>
#include <gui/gui.h>
#include <backend.h>
#include <utils/hrfreq.h>
#include <math.h>
#include <cmath>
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
    frequency = 0;
    limitFreq = false;
    minFreq = 0;
    maxFreq = 999999999999ULL;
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

static const char* formatStepLabel(uint64_t stepHz, char* out, size_t outSize) {
    if (stepHz >= 1000000ULL) {
        if (stepHz % 1000000ULL == 0) { snprintf(out, outSize, "%lluM", (unsigned long long)(stepHz / 1000000ULL)); }
        else { snprintf(out, outSize, "%.2gM", (double)stepHz / 1e6); }
    }
    else if (stepHz >= 1000ULL) {
        if (stepHz % 1000ULL == 0) { snprintf(out, outSize, "%lluk", (unsigned long long)(stepHz / 1000ULL)); }
        else if (stepHz % 100ULL == 0) { snprintf(out, outSize, "%.1fk", (double)stepHz / 1e3); }
        else { snprintf(out, outSize, "%.2fk", (double)stepHz / 1e3); }
    }
    else {
        snprintf(out, outSize, "%lluHz", (unsigned long long)stepHz);
    }
    return out;
}

void FrequencySelect::stepBy(int64_t deltaHz) {
    int64_t cur = (int64_t)frequency;
    int64_t next = cur + deltaHz;
    if (next < 0) { next = 0; }
    if (next > 999999999999LL) { next = 999999999999LL; }
    if (limitFreq && minFreq <= maxFreq) {
        next = std::clamp<int64_t>(next, (int64_t)minFreq, (int64_t)maxFreq);
    }
    if ((uint64_t)next != frequency) {
        setFrequency(next);
        frequencyChanged = true;
    }
}

float FrequencySelect::getTouchWidth() const {
#ifdef __ANDROID__
    ImGui::PushFont(style::bigFont);
    ImVec2 dSz = ImGui::CalcTextSize("0");
    ImVec2 cSz = ImGui::CalcTextSize(".");
    float readH = dSz.y + (10.0f * style::uiScale);
    ImGui::PopFont();
    float stepBtnW = std::clamp<float>(readH * 0.88f, 28.0f * style::uiScale, 40.0f * style::uiScale);
    float pillPadX = 10.0f * style::uiScale;
    float unitBadgeW = std::max<float>(ImGui::CalcTextSize("100Hz").x, ImGui::CalcTextSize("12.5k").x) + (10.0f * style::uiScale);
    float totalTextW = (12.0f * dSz.x) + (3.0f * cSz.x);
    float centerW = totalTextW + (pillPadX * 2.0f) + unitBadgeW;
    return stepBtnW + centerW + stepBtnW;
#else
    return 0.0f;
#endif
}

void FrequencySelect::drawTouchKeypad() {
#ifdef __ANDROID__
    if (openKeypadRequested) {
        ImGui::OpenPopup("Tune Frequency##sdrpp_freq_keypad");
        openKeypadRequested = false;
        keypadOpen = true;
        inputBuf[0] = '\0';
    }

    ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    bool wideModal = (displaySize.x >= 560.0f * style::uiScale);
    float popupW = wideModal
        ? std::clamp<float>(displaySize.x * 0.80f, 500.0f * style::uiScale, 680.0f * style::uiScale)
        : std::clamp<float>(displaySize.x * 0.94f, 260.0f * style::uiScale, 380.0f * style::uiScale);
    float maxPopupH = std::max<float>(200.0f, displaySize.y * 0.92f);

    ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5f, displaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(popupW, 0.0f), ImGuiCond_Always);

    ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab);
    ImVec4 accentHover = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrabActive);
    ImVec4 accentDim(accent.x, accent.y, accent.z, 0.22f);
    ImVec4 accentBorder(accent.x, accent.y, accent.z, 0.65f);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * style::uiScale, 10.0f * style::uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.0f * style::uiScale);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::BeginPopupModal("Tune Frequency##sdrpp_freq_keypad", &keypadOpen, flags)) {
        float availW = ImGui::GetContentRegionAvail().x;
        float spX = ImGui::GetStyle().ItemSpacing.x;
        float spY = ImGui::GetStyle().ItemSpacing.y;
        ImDrawList* dl = ImGui::GetWindowDrawList();

        auto applyFreqVal = [&](double val, bool closeModal = true) {
            if (std::isfinite(val) && val >= 0.0) {
                val = std::min<double>(val, 999999999999.0);
                int64_t newFreq = (int64_t)llround(val);
                if (limitFreq && minFreq <= maxFreq) {
                    newFreq = std::clamp<int64_t>(newFreq, (int64_t)minFreq, (int64_t)maxFreq);
                }
                setFrequency(newFreq);
                frequencyChanged = true;
            }
            if (closeModal) {
                keypadOpen = false;
                ImGui::CloseCurrentPopup();
            }
        };

        auto applyUnit = [&](double mult) {
            if (inputBuf[0] != '\0') {
                applyFreqVal(atof(inputBuf) * mult, true);
            }
            else {
                keypadOpen = false;
                ImGui::CloseCurrentPopup();
            }
        };

        auto appendChar = [&](char c) {
            size_t len = strlen(inputBuf);
            if (len >= 18) { return; }
            if (c == '.' && strchr(inputBuf, '.') != NULL) { return; }
            inputBuf[len] = c;
            inputBuf[len + 1] = '\0';
        };

        // ===== Header Row =====
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, accent);
        ImGui::TextUnformatted("TUNE");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextUnformatted("Frequency");
        ImGui::SameLine();
        char stepLabel[24];
        formatStepLabel(stepHz, stepLabel, sizeof(stepLabel));
        std::string curInfo = "  " + hrfreq::toString(frequency) + "   |   Step " + stepLabel;
        ImGui::TextDisabled("%s", curInfo.c_str());

        float closeDim = ImGui::GetFrameHeight();
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - closeDim);
        if (ImGui::Button("X##freq_close", ImVec2(closeDim, closeDim))) {
            keypadOpen = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::Separator();

        // ===== Display Row with inline fine -/+ nudge buttons =====
        ImGui::PushFont(style::bigFont);
        float dispH = ImGui::GetTextLineHeight() + (12.0f * style::uiScale);
        ImGui::PopFont();
        float nudgeW = std::clamp<float>(dispH * 1.05f, 34.0f * style::uiScale, 48.0f * style::uiScale);
        float dispW = std::max<float>(100.0f, availW - (nudgeW * 2.0f) - (spX * 2.0f));

        ImGui::PushFont(style::bigFont);
        if (ImGui::Button("-##kp_step_dn", ImVec2(nudgeW, dispH))) {
            stepBy(-(int64_t)stepHz);
        }
        ImGui::PopFont();
        ImGui::SameLine();

        // Elevated display box
        ImVec2 pMin = ImGui::GetCursorScreenPos();
        ImVec2 pMax(pMin.x + dispW, pMin.y + dispH);
        bool hasInput = (inputBuf[0] != '\0');
        dl->AddRectFilled(pMin, pMax, ImGui::GetColorU32(ImGuiCol_MenuBarBg), 8.0f * style::uiScale);
        dl->AddRect(pMin, pMax, hasInput ? ImGui::GetColorU32(accentBorder) : ImGui::GetColorU32(ImGuiCol_Border), 8.0f * style::uiScale, 0, hasInput ? 1.5f : 1.0f);

        // Live preview hint on the left side when typing
        if (hasInput) {
            double typedVal = atof(inputBuf);
            double autoMult = (strchr(inputBuf, '.') != NULL) ? 1e6 : 1.0;
            if (std::isfinite(typedVal) && typedVal >= 0.0 && typedVal * autoMult <= 999999999999.0) {
                std::string prev = "= " + hrfreq::toString(typedVal * autoMult);
                ImVec2 prSz = ImGui::CalcTextSize(prev.c_str());
                dl->AddText(ImVec2(pMin.x + (10.0f * style::uiScale), pMin.y + ((dispH - prSz.y) * 0.5f)),
                            ImGui::GetColorU32(accent), prev.c_str());
            }
        }
        else {
            const char* hint = "Enter freq or tap band";
            ImVec2 hSz = ImGui::CalcTextSize(hint);
            dl->AddText(ImVec2(pMin.x + (10.0f * style::uiScale), pMin.y + ((dispH - hSz.y) * 0.5f)),
                        ImGui::GetColorU32(ImGuiCol_TextDisabled), hint);
        }

        // Right-aligned big entry text (falls back to current freq when input is empty)
        ImGui::PushFont(style::bigFont);
        std::string shownStr;
        if (hasInput) {
            shownStr = inputBuf;
        }
        else {
            // Clean dotted MHz-friendly display
            char tmp[32];
            snprintf(tmp, sizeof(tmp), "%03llu.%03llu.%03llu.%03llu",
                     (unsigned long long)((frequency / 1000000000ULL) % 1000ULL),
                     (unsigned long long)((frequency / 1000000ULL) % 1000ULL),
                     (unsigned long long)((frequency / 1000ULL) % 1000ULL),
                     (unsigned long long)(frequency % 1000ULL));
            const char* p = tmp;
            while (*p == '0' && *(p + 1) != '\0') { p++; if (*p == '.') { p++; } }
            shownStr = p;
        }
        ImVec2 txtSz = ImGui::CalcTextSize(shownStr.c_str());
        float tx = std::max<float>(pMin.x + (10.0f * style::uiScale), pMax.x - txtSz.x - (12.0f * style::uiScale));
        float ty = pMin.y + ((dispH - txtSz.y) * 0.5f);
        dl->AddText(ImVec2(tx, ty), ImGui::GetColorU32(hasInput ? ImGuiCol_Text : ImGuiCol_TextDisabled), shownStr.c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(dispW, dispH));

        ImGui::SameLine();
        ImGui::PushFont(style::bigFont);
        if (ImGui::Button("+##kp_step_up", ImVec2(nudgeW, dispH))) {
            stepBy((int64_t)stepHz);
        }
        ImGui::PopFont();

        ImGui::Spacing();

        // Compute row heights dynamically to fit any landscape screen cleanly
        float usedTopH = ImGui::GetFrameHeight() + dispH + (spY * 6.0f) + (26.0f * style::uiScale);
        float rowsBudget = std::max<float>(120.0f, maxPopupH - usedTopH);
        float unitH = std::clamp<float>(rowsBudget * (wideModal ? 0.145f : 0.125f), 20.0f * style::uiScale, 32.0f * style::uiScale);
        float btnH = std::clamp<float>(rowsBudget * (wideModal ? 0.175f : 0.145f), 22.0f * style::uiScale, 40.0f * style::uiScale);
        float utilH = unitH;

        auto drawNumpadColumn = [&](float colW) {
            // Unit multiplier row (quick enter: e.g. "100.5" + "MHz")
            float unitW = (colW - (spX * 3.0f)) / 4.0f;
            ImGui::PushStyleColor(ImGuiCol_Button, accentDim);
            ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
            ImGui::PushStyleColor(ImGuiCol_Text, accentHover);
            if (ImGui::Button("Hz", ImVec2(unitW, unitH))) { applyUnit(1.0); }
            ImGui::SameLine();
            if (ImGui::Button("kHz", ImVec2(unitW, unitH))) { applyUnit(1e3); }
            ImGui::SameLine();
            if (ImGui::Button("MHz", ImVec2(unitW, unitH))) { applyUnit(1e6); }
            ImGui::SameLine();
            if (ImGui::Button("GHz", ImVec2(unitW, unitH))) { applyUnit(1e9); }
            ImGui::PopStyleColor(3);

            // 3x4 tactile digit keypad
            float keyW = (colW - (spX * 2.0f)) / 3.0f;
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
                    bool isDel = (strcmp(label, "DEL") == 0);
                    if (!isDel) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
                    }
                    if (ImGui::Button(label, ImVec2(keyW, btnH))) {
                        if (isDel) {
                            size_t len = strlen(inputBuf);
                            if (len > 0) { inputBuf[len - 1] = '\0'; }
                        }
                        else {
                            appendChar(label[0]);
                        }
                    }
                    if (!isDel) {
                        ImGui::PopStyleColor();
                    }
                }
            }

            // Action row: Clear / Paste / Cancel / Tune
            float utilW = (colW - (spX * 3.0f)) / 4.0f;
            if (ImGui::Button("Clear", ImVec2(utilW, utilH))) {
                inputBuf[0] = '\0';
            }
            ImGui::SameLine();
            if (ImGui::Button("Paste", ImVec2(utilW, utilH))) {
                const char* clip = ImGui::GetClipboardText();
                if (clip && clip[0] != '\0') {
                    double newFreq;
                    if (hrfreq::fromString(clip, newFreq) && std::isfinite(newFreq)) {
                        applyFreqVal(fabs(newFreq), true);
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(utilW, utilH))) {
                keypadOpen = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(accent.x * 0.78f, accent.y * 0.78f, accent.z * 0.78f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, accentHover);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.04f, 0.06f, 0.10f, 1.0f));
            if (ImGui::Button("Tune", ImVec2(utilW, utilH))) {
                // Intuitive default: decimal (e.g. 100.5) assumes MHz, integer assumes Hz
                applyUnit((strchr(inputBuf, '.') != NULL) ? 1e6 : 1.0);
            }
            ImGui::PopStyleColor(4);
        };

        auto drawStepAndBands = [&](float colW) {
            struct StepOpt { const char* label; uint64_t hz; };
            static const StepOpt steps[] = {
                { "100", 100 }, { "1k", 1000 }, { "2.5k", 2500 }, { "5k", 5000 }, { "6.25k", 6250 },
                { "10k", 10000 }, { "12.5k", 12500 }, { "25k", 25000 }, { "50k", 50000 }, { "100k", 100000 },
                { "250k", 250000 }, { "500k", 500000 }, { "1M", 1000000 }, { "5M", 5000000 }, { "10M", 10000000 }
            };

            ImGui::TextDisabled("TUNING STEP (- / +)");
            const int stepCols = 5;
            float sW = (colW - (spX * (stepCols - 1))) / (float)stepCols;
            float sH = std::clamp<float>(unitH * 0.90f, 20.0f * style::uiScale, 28.0f * style::uiScale);
            for (int i = 0; i < (int)(sizeof(steps) / sizeof(steps[0])); i++) {
                if (i % stepCols != 0) { ImGui::SameLine(); }
                bool active = (stepHz == steps[i].hz);
                if (active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(accent.x * 0.80f, accent.y * 0.80f, accent.z * 0.80f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.04f, 0.06f, 0.10f, 1.0f));
                }
                std::string bid = std::string(steps[i].label) + "##step_opt";
                if (ImGui::Button(bid.c_str(), ImVec2(sW, sH))) {
                    stepHz = steps[i].hz;
                }
                if (active) {
                    ImGui::PopStyleColor(2);
                }
            }

            ImGui::Spacing();
            ImGui::TextDisabled("QUICK BANDS");

            struct BandPreset { const char* name; const char* sub; double hz; };
            static const BandPreset bands[] = {
                { "AM",    "1 MHz",     1.0e6 },
                { "80m",   "3.573 M",   3.573e6 },
                { "40m",   "7.074 M",   7.074e6 },
                { "20m",   "14.074 M",  14.074e6 },
                { "CB",    "27.205 M",  27.205e6 },
                { "FM",    "100 MHz",   100.0e6 },
                { "Air",   "121.5 M",   121.5e6 },
                { "2m",    "145.5 M",   145.5e6 },
                { "ISS",   "145.8 M",   145.8e6 },
                { "70cm",  "433.92 M",  433.92e6 },
                { "PMR",   "446.0 M",   446.00625e6 },
                { "ADS-B", "1090 M",    1090.0e6 }
            };

            const int bandCols = 3;
            float bW = (colW - (spX * (bandCols - 1))) / (float)bandCols;
            float bH = std::clamp<float>(btnH * 0.90f, 24.0f * style::uiScale, 36.0f * style::uiScale);
            for (int i = 0; i < (int)(sizeof(bands) / sizeof(bands[0])); i++) {
                if (i % bandCols != 0) { ImGui::SameLine(); }
                bool isNear = (fabs((double)frequency - bands[i].hz) < 1000.0);
                if (isNear) {
                    ImGui::PushStyleColor(ImGuiCol_Button, accentDim);
                    ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
                }
                else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetStyleColorVec4(ImGuiCol_Border));
                }
                char lbl[48];
                snprintf(lbl, sizeof(lbl), "%s##band_%d", bands[i].name, i);
                if (ImGui::Button(lbl, ImVec2(bW, bH))) {
                    applyFreqVal(bands[i].hz, true);
                }
                ImGui::PopStyleColor(2);
            }
        };

        if (wideModal) {
            float gap = 14.0f * style::uiScale;
            float leftW = floorf((availW - gap) * 0.54f);
            float rightW = std::max<float>(120.0f, availW - gap - leftW);

            ImGui::BeginGroup();
            drawNumpadColumn(leftW);
            ImGui::EndGroup();

            ImGui::SameLine(0.0f, gap);

            // Subtle vertical divider
            ImVec2 divP = ImGui::GetCursorScreenPos();
            float divX = divP.x - (gap * 0.5f);
            float divH = unitH + (btnH * 4.0f) + utilH + (spY * 5.0f);
            dl->AddLine(ImVec2(divX, divP.y), ImVec2(divX, divP.y + divH), ImGui::GetColorU32(ImGuiCol_Separator), 1.0f);

            ImGui::BeginGroup();
            drawStepAndBands(rightW);
            ImGui::EndGroup();
        }
        else {
            drawNumpadColumn(availW);
            ImGui::Spacing();
            ImGui::Separator();
            drawStepAndBands(availW);
        }

        // Clean outside-tap dismissal (ignore the opening frame)
        if (!ImGui::IsWindowAppearing() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ImVec2 mp = ImGui::GetMousePos();
            ImVec2 wp = ImGui::GetWindowPos();
            ImVec2 ws = ImGui::GetWindowSize();
            bool inside = (mp.x >= wp.x && mp.x <= wp.x + ws.x && mp.y >= wp.y && mp.y <= wp.y + ws.y);
            if (mp.x >= 0.0f && !inside) {
                keypadOpen = false;
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::EndPopup();
    }
    else {
        keypadOpen = false;
    }
    ImGui::PopStyleVar(2);
#endif
}

void FrequencySelect::draw() {
#ifdef __ANDROID__
    auto window = ImGui::GetCurrentWindow();
    ImDrawList* dl = window->DrawList;
    ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab);
    ImU32 disabledColor = ImGui::GetColorU32(ImGuiCol_Text, 0.24f);
    ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
    ImU32 bgCol = ImGui::GetColorU32(ImGuiCol_MenuBarBg, 0.96f);
    ImU32 borderCol = ImGui::GetColorU32(ImGuiCol_Border);
    ImU32 accentCol = ImGui::GetColorU32(accent);
    ImU32 accentBg = ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.14f));
    ImU32 sepCol = ImGui::GetColorU32(ImGuiCol_Separator, 0.7f);

    // Measure pill geometry
    ImGui::PushFont(style::bigFont);
    ImVec2 digitSz = ImGui::CalcTextSize("0");
    ImVec2 commaSz = ImGui::CalcTextSize(".");
    float padY = 5.0f * style::uiScale;
    float pillH = digitSz.y + (padY * 2.0f);
    float totalTextW = (12.0f * digitSz.x) + (3.0f * commaSz.x);
    ImGui::PopFont();

    float stepBtnW = std::clamp<float>(pillH * 0.88f, 28.0f * style::uiScale, 40.0f * style::uiScale);
    float pillPadX = 10.0f * style::uiScale;
    float unitBadgeW = std::max<float>(ImGui::CalcTextSize("100Hz").x, ImGui::CalcTextSize("12.5k").x) + (10.0f * style::uiScale);
    float centerW = totalTextW + (pillPadX * 2.0f) + unitBadgeW;
    float totalW = stepBtnW + centerW + stepBtnW;

    ImVec2 pillMin = ImGui::GetCursorScreenPos();
    ImVec2 pillMax(pillMin.x + totalW, pillMin.y + pillH);
    float rounding = 9.0f * style::uiScale;

    // Unified elevated pill background & border
    dl->AddRectFilled(pillMin, pillMax, bgCol, rounding);
    dl->AddRect(pillMin, pillMax, borderCol, rounding, 0, 1.0f);

    // Left "-" step button
    ImVec2 minusMin = pillMin;
    ImVec2 minusMax(pillMin.x + stepBtnW, pillMax.y);
    ImGui::SetCursorScreenPos(minusMin);
    bool minusClicked = ImGui::InvisibleButton("##freq_step_minus", ImVec2(stepBtnW, pillH));
    bool minusHeld = ImGui::IsItemActive();
    if (minusHeld) {
        dl->AddRectFilled(minusMin, minusMax, accentBg, rounding, ImDrawFlags_RoundCornersLeft);
    }
    if (minusClicked) {
        stepBy(-(int64_t)stepHz);
    }
    // Crisp vector minus glyph
    {
        float cx = (minusMin.x + minusMax.x) * 0.5f;
        float cy = (minusMin.y + minusMax.y) * 0.5f;
        float hw = 5.0f * style::uiScale;
        dl->AddLine(ImVec2(cx - hw, cy), ImVec2(cx + hw, cy), minusHeld ? accentCol : textColor, std::max<float>(1.6f, 1.4f * style::uiScale));
    }
    dl->AddLine(ImVec2(minusMax.x, pillMin.y + 4.0f * style::uiScale), ImVec2(minusMax.x, pillMax.y - 4.0f * style::uiScale), sepCol, 1.0f);

    // Center readout tap area
    ImVec2 midMin(minusMax.x, pillMin.y);
    ImVec2 midMax(midMin.x + centerW, pillMax.y);
    ImGui::SetCursorScreenPos(midMin);
    bool midClicked = ImGui::InvisibleButton("##sdrpp_freq_tap_btn", ImVec2(centerW, pillH));
    bool midActive = ImGui::IsItemActive();
    if (midActive || keypadOpen) {
        dl->AddRectFilled(midMin, midMax, accentBg);
    }
    if (midClicked && !keypadOpen) {
        openKeypadRequested = true;
    }

    // Draw crisp 12-digit readout (dimmed leading zeros, subtle dots)
    ImGui::PushFont(style::bigFont);
    float drawX = midMin.x + pillPadX;
    float drawY = midMin.y + padY;
    bool zeros = true;
    for (int i = 0; i < 12; i++) {
        if (digits[i] != 0) { zeros = false; }
        sprintf(buf, "%d", digits[i]);
        dl->AddText(ImVec2(drawX, drawY), zeros ? disabledColor : textColor, buf);
        drawX += digitSz.x;
        if ((i + 1) % 3 == 0 && i < 11) {
            ImU32 dotCol = zeros ? disabledColor : ImGui::GetColorU32(ImGuiCol_SliderGrab, 0.78f);
            dl->AddText(ImVec2(drawX, drawY), dotCol, ".");
            drawX += commaSz.x;
        }
    }
    ImGui::PopFont();

    // Right stacked unit + active step badge inside the center pill
    char stepLbl[20];
    formatStepLabel(stepHz, stepLbl, sizeof(stepLbl));
    float badgeX = drawX + (5.0f * style::uiScale);
    float lineH = ImGui::GetTextLineHeight();
    dl->AddText(ImVec2(badgeX, midMin.y + (pillH * 0.5f) - lineH + (1.0f * style::uiScale)), accentCol, "Hz");
    dl->AddText(ImVec2(badgeX, midMin.y + (pillH * 0.5f) - (1.0f * style::uiScale)), ImGui::GetColorU32(ImGuiCol_TextDisabled), stepLbl);

    // Right "+" step button
    ImVec2 plusMin(midMax.x, pillMin.y);
    ImVec2 plusMax = pillMax;
    dl->AddLine(ImVec2(plusMin.x, pillMin.y + 4.0f * style::uiScale), ImVec2(plusMin.x, pillMax.y - 4.0f * style::uiScale), sepCol, 1.0f);
    ImGui::SetCursorScreenPos(plusMin);
    bool plusClicked = ImGui::InvisibleButton("##freq_step_plus", ImVec2(stepBtnW, pillH));
    bool plusHeld = ImGui::IsItemActive();
    if (plusHeld) {
        dl->AddRectFilled(plusMin, plusMax, accentBg, rounding, ImDrawFlags_RoundCornersRight);
    }
    if (plusClicked) {
        stepBy((int64_t)stepHz);
    }
    // Crisp vector plus glyph
    {
        float cx = (plusMin.x + plusMax.x) * 0.5f;
        float cy = (plusMin.y + plusMax.y) * 0.5f;
        float hw = 5.0f * style::uiScale;
        float th = std::max<float>(1.6f, 1.4f * style::uiScale);
        dl->AddLine(ImVec2(cx - hw, cy), ImVec2(cx + hw, cy), plusHeld ? accentCol : textColor, th);
        dl->AddLine(ImVec2(cx, cy - hw), ImVec2(cx, cy + hw), plusHeld ? accentCol : textColor, th);
    }

    // Restore cursor after the whole pill cleanly
    ImGui::SetCursorScreenPos(ImVec2(pillMin.x, pillMax.y));
    ImGui::Dummy(ImVec2(totalW, 0.0f));

    digitHovered = false;
    drawTouchKeypad();

    uint64_t freq = 0;
    for (int i = 0; i < 12; i++) {
        freq += (uint64_t)digits[i] * (uint64_t)llround(pow(10.0, 11 - i));
    }

    uint64_t orig = freq;
    if (limitFreq && minFreq <= maxFreq) {
        freq = std::clamp<uint64_t>(freq, minFreq, maxFreq);
        if (freq != orig) {
            setFrequency(freq);
        }
        else {
            frequency = orig;
        }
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
                for (int j = 0; j < chars.Size && (i + j) < 12; j++) {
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
                    if (hrfreq::fromString(clip, newFreq) && std::isfinite(newFreq)) {
                        double clamped = std::min<double>(fabs(newFreq), 999999999999.0);
                        int64_t nextFreq = (int64_t)llround(clamped);
                        if (limitFreq && minFreq <= maxFreq) {
                            nextFreq = std::clamp<int64_t>(nextFreq, (int64_t)minFreq, (int64_t)maxFreq);
                        }
                        setFrequency(nextFreq);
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
    if (limitFreq && minFreq <= maxFreq) {
        freq = std::clamp<uint64_t>(freq, minFreq, maxFreq);
        if (freq != orig) {
            setFrequency(freq);
        }
        else {
            frequency = orig;
        }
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