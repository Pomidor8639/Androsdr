#include <gui/main_window.h>
#include <gui/gui.h>
#include "imgui.h"
#include <stdio.h>
#include <thread>
#include <complex>
#include <gui/widgets/waterfall.h>
#include <gui/widgets/frequency_select.h>
#include <signal_path/iq_frontend.h>
#include <gui/icons.h>
#include <gui/widgets/bandplan.h>
#include <gui/style.h>
#include <config.h>
#include <signal_path/signal_path.h>
#include <core.h>
#include <gui/menus/source.h>
#include <gui/menus/display.h>
#include <gui/menus/bandplan.h>
#include <gui/menus/sink.h>
#include <gui/menus/vfo_color.h>
#include <gui/menus/module_manager.h>
#include <gui/menus/theme.h>
#include <gui/dialogs/credits.h>
#include <filesystem>
#include <signal_path/source.h>
#include <gui/dialogs/loading_screen.h>
#include <gui/colormaps.h>
#include <gui/widgets/snr_meter.h>
#include <gui/tuner.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <version.h>
#ifdef __ANDROID__
#include <android_backend.h>
#endif

void MainWindow::init() {
    LoadingScreen::show("Initializing UI");
    gui::waterfall.init();
    gui::waterfall.setRawFFTSize(fftSize);

    credits::init();

    core::configManager.acquire();
    json menuElements = core::configManager.conf["menuElements"];
    std::string modulesDir = core::configManager.conf["modulesDirectory"];
    std::string resourcesDir = core::configManager.conf["resourcesDirectory"];
    core::configManager.release();

    // Assert that directories are absolute
    modulesDir = std::filesystem::absolute(modulesDir).string();
    resourcesDir = std::filesystem::absolute(resourcesDir).string();

    // Load menu elements
    gui::menu.order.clear();
    for (auto& elem : menuElements) {
        if (!elem.contains("name")) {
            flog::error("Menu element is missing name key");
            continue;
        }
        if (!elem["name"].is_string()) {
            flog::error("Menu element name isn't a string");
            continue;
        }
        if (!elem.contains("open")) {
            flog::error("Menu element is missing open key");
            continue;
        }
        if (!elem["open"].is_boolean()) {
            flog::error("Menu element name isn't a string");
            continue;
        }
        Menu::MenuOption_t opt;
        opt.name = elem["name"];
        opt.open = elem["open"];
        gui::menu.order.push_back(opt);
    }

    gui::menu.registerEntry("Source", sourcemenu::draw, NULL);
    gui::menu.registerEntry("Sinks", sinkmenu::draw, NULL);
    gui::menu.registerEntry("Band Plan", bandplanmenu::draw, NULL);
    gui::menu.registerEntry("Display", displaymenu::draw, NULL);
    gui::menu.registerEntry("Theme", thememenu::draw, NULL);
    gui::menu.registerEntry("VFO Color", vfo_color_menu::draw, NULL);
    gui::menu.registerEntry("Module Manager", module_manager_menu::draw, NULL);

    gui::freqSelect.init();

    // Set default values for waterfall in case no source init's it
    gui::waterfall.setBandwidth(8000000);
    gui::waterfall.setViewBandwidth(8000000);

    fft_in = (fftwf_complex*)fftwf_malloc(sizeof(fftwf_complex) * fftSize);
    fft_out = (fftwf_complex*)fftwf_malloc(sizeof(fftwf_complex) * fftSize);
    fftwPlan = fftwf_plan_dft_1d(fftSize, fft_in, fft_out, FFTW_FORWARD, FFTW_ESTIMATE);

    sigpath::iqFrontEnd.init(&dummyStream, 8000000, true, 1, false, 1024, 20.0, IQFrontEnd::FFTWindow::NUTTALL, acquireFFTBuffer, releaseFFTBuffer, this);
    sigpath::iqFrontEnd.start();

    vfoCreatedHandler.handler = vfoAddedHandler;
    vfoCreatedHandler.ctx = this;
    sigpath::vfoManager.onVfoCreated.bindHandler(&vfoCreatedHandler);

    flog::info("Loading modules");

    // Load modules from /module directory
    if (std::filesystem::is_directory(modulesDir)) {
        for (const auto& file : std::filesystem::directory_iterator(modulesDir)) {
            std::string path = file.path().generic_string();
            if (file.path().extension().generic_string() != SDRPP_MOD_EXTENTSION) {
                continue;
            }
            if (!file.is_regular_file()) { continue; }
            flog::info("Loading {0}", path);
            LoadingScreen::show("Loading " + file.path().filename().string());
            core::moduleManager.loadModule(path);
        }
    }
    else {
        flog::warn("Module directory {0} does not exist, not loading modules from directory", modulesDir);
    }

    // Read module config
    core::configManager.acquire();
    std::vector<std::string> modules = core::configManager.conf["modules"];
    auto modList = core::configManager.conf["moduleInstances"].items();
    core::configManager.release();

    // Load additional modules specified through config
    for (auto const& path : modules) {
#ifndef __ANDROID__
        std::string apath = std::filesystem::absolute(path).string();
        flog::info("Loading {0}", apath);
        LoadingScreen::show("Loading " + std::filesystem::path(path).filename().string());
        core::moduleManager.loadModule(apath);
#else
        core::moduleManager.loadModule(path);
#endif
    }

    // Create module instances
    for (auto const& [name, _module] : modList) {
        std::string mod = _module["module"];
        bool enabled = _module["enabled"];
        flog::info("Initializing {0} ({1})", name, mod);
        LoadingScreen::show("Initializing " + name + " (" + mod + ")");
        core::moduleManager.createInstance(name, mod);
        if (!enabled) { core::moduleManager.disableInstance(name); }
    }

    // Load color maps
    LoadingScreen::show("Loading color maps");
    flog::info("Loading color maps");
    if (std::filesystem::is_directory(resourcesDir + "/colormaps")) {
        for (const auto& file : std::filesystem::directory_iterator(resourcesDir + "/colormaps")) {
            std::string path = file.path().generic_string();
            LoadingScreen::show("Loading " + file.path().filename().string());
            flog::info("Loading {0}", path);
            if (file.path().extension().generic_string() != ".json") {
                continue;
            }
            if (!file.is_regular_file()) { continue; }
            colormaps::loadMap(path);
        }
    }
    else {
        flog::warn("Color map directory {0} does not exist, not loading modules from directory", modulesDir);
    }

    if (colormaps::maps.find("Turbo") != colormaps::maps.end()) {
        gui::waterfall.updatePalletteFromArray(colormaps::maps["Turbo"].map, colormaps::maps["Turbo"].entryCount);
    }

    sourcemenu::init();
    sinkmenu::init();
    bandplanmenu::init();
    displaymenu::init();
    vfo_color_menu::init();
    module_manager_menu::init();

    // TODO for 0.2.5
    // Fix gain not updated on startup, soapysdr

    // Update UI settings
    LoadingScreen::show("Loading configuration");
    core::configManager.acquire();
    fftMin = core::configManager.conf["min"];
    fftMax = core::configManager.conf["max"];
    gui::waterfall.setFFTMin(fftMin);
    gui::waterfall.setWaterfallMin(fftMin);
    gui::waterfall.setFFTMax(fftMax);
    gui::waterfall.setWaterfallMax(fftMax);

    double frequency = core::configManager.conf["frequency"];

    showMenu = core::configManager.conf["showMenu"];
    startedWithMenuClosed = !showMenu;

    gui::freqSelect.setFrequency(frequency);
    gui::freqSelect.frequencyChanged = false;
    sigpath::sourceManager.tune(frequency);
    gui::waterfall.setCenterFrequency(frequency);
    bw = 1.0;
    gui::waterfall.vfoFreqChanged = false;
    gui::waterfall.centerFreqMoved = false;
    gui::waterfall.selectFirstVFO();

    menuWidth = core::configManager.conf["menuWidth"];
    newWidth = menuWidth;

    fftHeight = core::configManager.conf["fftHeight"];
    gui::waterfall.setFFTHeight(fftHeight);

    tuningMode = core::configManager.conf["centerTuning"] ? tuner::TUNER_MODE_CENTER : tuner::TUNER_MODE_NORMAL;
    gui::waterfall.VFOMoveSingleClick = (tuningMode == tuner::TUNER_MODE_CENTER);

    core::configManager.release();

    // Correct the offset of all VFOs so that they fit on the screen
    float finalBwHalf = gui::waterfall.getBandwidth() / 2.0;
    for (auto& [_name, _vfo] : gui::waterfall.vfos) {
        if (_vfo->lowerOffset < -finalBwHalf) {
            sigpath::vfoManager.setCenterOffset(_name, (_vfo->bandwidth / 2) - finalBwHalf);
            continue;
        }
        if (_vfo->upperOffset > finalBwHalf) {
            sigpath::vfoManager.setCenterOffset(_name, finalBwHalf - (_vfo->bandwidth / 2));
            continue;
        }
    }

    autostart = core::args["autostart"].b();
    initComplete = true;

    core::moduleManager.doPostInitAll();
}

float* MainWindow::acquireFFTBuffer(void* ctx) {
    return gui::waterfall.getFFTBuffer();
}

void MainWindow::releaseFFTBuffer(void* ctx) {
    gui::waterfall.pushFFT();
}

void MainWindow::vfoAddedHandler(VFOManager::VFO* vfo, void* ctx) {
    MainWindow* _this = (MainWindow*)ctx;
    std::string name = vfo->getName();
    core::configManager.acquire();
    if (!core::configManager.conf["vfoOffsets"].contains(name)) {
        core::configManager.release();
        return;
    }
    double offset = core::configManager.conf["vfoOffsets"][name];
    core::configManager.release();

    double viewBW = gui::waterfall.getViewBandwidth();
    double viewOffset = gui::waterfall.getViewOffset();

    double viewLower = viewOffset - (viewBW / 2.0);
    double viewUpper = viewOffset + (viewBW / 2.0);

    double newOffset = std::clamp<double>(offset, viewLower, viewUpper);

    sigpath::vfoManager.setCenterOffset(name, _this->initComplete ? newOffset : offset);
}

void MainWindow::draw() {
#ifdef __ANDROID__
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("Main", NULL, WINDOW_FLAGS);
    ImGui::PopStyleVar();
#else
    ImGui::Begin("Main", NULL, WINDOW_FLAGS);
#endif
    ImVec4 textCol = ImGui::GetStyleColorVec4(ImGuiCol_Text);

    ImGui::WaterfallVFO* vfo = NULL;
    if (gui::waterfall.selectedVFO != "") {
        auto vfoIt = gui::waterfall.vfos.find(gui::waterfall.selectedVFO);
        if (vfoIt != gui::waterfall.vfos.end()) {
            vfo = vfoIt->second;
        }
    }

    // Handle VFO movement
    if (vfo != NULL) {
        if (vfo->centerOffsetChanged) {
            if (tuningMode == tuner::TUNER_MODE_CENTER) {
                tuner::tune(tuner::TUNER_MODE_CENTER, gui::waterfall.selectedVFO, gui::waterfall.getCenterFrequency() + vfo->generalOffset);
            }
            gui::freqSelect.setFrequency(gui::waterfall.getCenterFrequency() + vfo->generalOffset);
            gui::freqSelect.frequencyChanged = false;
            core::configManager.acquire();
            core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
            core::configManager.release(true);
        }
    }

    sigpath::vfoManager.updateFromWaterfall(&gui::waterfall);

    // Handle selection of another VFO
    if (gui::waterfall.selectedVFOChanged) {
        gui::freqSelect.setFrequency((vfo != NULL) ? (vfo->generalOffset + gui::waterfall.getCenterFrequency()) : gui::waterfall.getCenterFrequency());
        gui::waterfall.selectedVFOChanged = false;
        gui::freqSelect.frequencyChanged = false;
    }

    // Handle change in selected frequency
    if (gui::freqSelect.frequencyChanged) {
        gui::freqSelect.frequencyChanged = false;
        tuner::tune(tuningMode, gui::waterfall.selectedVFO, gui::freqSelect.frequency);
        if (vfo != NULL) {
            vfo->centerOffsetChanged = false;
            vfo->lowerOffsetChanged = false;
            vfo->upperOffsetChanged = false;
        }
        core::configManager.acquire();
        core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
        if (vfo != NULL) {
            core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
        }
        core::configManager.release(true);
    }

    // Handle dragging the frequency scale
    if (gui::waterfall.centerFreqMoved) {
        gui::waterfall.centerFreqMoved = false;
        sigpath::sourceManager.tune(gui::waterfall.getCenterFrequency());
        if (vfo != NULL) {
            gui::freqSelect.setFrequency(gui::waterfall.getCenterFrequency() + vfo->generalOffset);
        }
        else {
            gui::freqSelect.setFrequency(gui::waterfall.getCenterFrequency());
        }
        core::configManager.acquire();
        core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
        core::configManager.release(true);
    }

    int _fftHeight = gui::waterfall.getFFTHeight();
    if (fftHeight != _fftHeight && _fftHeight > 0) {
        fftHeight = _fftHeight;
        core::configManager.acquire();
        core::configManager.conf["fftHeight"] = fftHeight;
        core::configManager.release(true);
    }

#ifdef __ANDROID__
    // Refresh display cutout safe insets whenever screen dimensions change (e.g. rotation)
    ImVec2 rootWinSize = ImGui::GetWindowSize();
    if (rootWinSize.x != lastInsetWinW || rootWinSize.y != lastInsetWinH) {
        lastInsetWinW = rootWinSize.x;
        lastInsetWinH = rootWinSize.y;
        backend::getSafeInsets(safeInsetLeft, safeInsetTop, safeInsetRight, safeInsetBottom);
    }

    float padL = (float)safeInsetLeft;
    float padT = (float)safeInsetTop;
    float padR = (float)safeInsetRight;
    float padB = (float)safeInsetBottom;
    float availW = std::max<float>(100.0f, rootWinSize.x - padL - padR);
    float availH = std::max<float>(100.0f, rootWinSize.y - padT - padB);

    ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab);
    ImVec4 accentHover = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrabActive);
    ImVec4 accentTint(accent.x, accent.y, accent.z, 0.22f);
    ImVec4 accentBorder(accent.x, accent.y, accent.z, 0.70f);
    ImVec4 panelBg = ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg);
    panelBg.w = 0.94f;

    float outerPad = 5.0f * style::uiScale;
    ImGui::SetCursorPos(ImVec2(padL, padT));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(outerPad, outerPad));
    ImGui::BeginChild("AndroidSafeRoot", ImVec2(availW, availH), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    float innerW = ImGui::GetContentRegionAvail().x;
    float sp = ImGui::GetStyle().ItemSpacing.x;
    float barPadX = 8.0f * style::uiScale;
    float barPadY = 6.0f * style::uiScale;

    // Measure frequency pill width and button sizing to pick single-row vs compact layout accurately
    ImGui::PushFont(style::bigFont);
    float freqPillH = ImGui::CalcTextSize("0").y + (10.0f * style::uiScale);
    ImGui::PopFont();
    float freqPillW = gui::freqSelect.getTouchWidth();
    int btnPad = (int)std::max<float>(3.0f, 4.0f * style::uiScale);
    float fullBtnW = std::clamp<float>(freqPillH, 32.0f * style::uiScale, 42.0f * style::uiScale);
    float btnDim = std::max<float>(16.0f, fullBtnW - (btnPad * 2.0f));
    ImVec2 btnSize(btnDim, btnDim);

    float minSingleRowW = (barPadX * 2.0f) + (fullBtnW * 5.0f) + freqPillW + (190.0f * style::uiScale) + (sp * 7.0f);
    bool compactLayout = (innerW < minSingleRowW);

    if (!wfControlsInitialized) {
        showWfControls = !compactLayout;
        wfControlsInitialized = true;
    }

    // Helpers: crisp rounded touch buttons with clear active states
    auto drawMenuBtn = [&]() {
        ImGui::PushID("sdrpp_menu_btn");
        if (showMenu) {
            ImGui::PushStyleColor(ImGuiCol_Button, accentTint);
            ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
        }
        if (ImGui::ImageButton(icons::MENU, btnSize, ImVec2(0, 0), ImVec2(1, 1), btnPad, ImVec4(0, 0, 0, 0), showMenu ? accentHover : textCol)) {
            showMenu = !showMenu;
            core::configManager.acquire();
            core::configManager.conf["showMenu"] = showMenu;
            core::configManager.release(true);
        }
        if (showMenu) { ImGui::PopStyleColor(2); }
        ImGui::PopID();
    };

    auto drawPlayBtn = [&]() {
        bool tmpPlayState = playing;
        if (playButtonLocked && !tmpPlayState) { style::beginDisabled(); }
        if (playing) {
            ImGui::PushID("sdrpp_stop_btn");
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.86f, 0.19f, 0.24f, 0.92f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.25f, 0.30f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75f, 0.14f, 0.19f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.45f, 0.48f, 0.85f));
            if (ImGui::ImageButton(icons::STOP, btnSize, ImVec2(0, 0), ImVec2(1, 1), btnPad, ImVec4(0, 0, 0, 0), ImVec4(1, 1, 1, 1))) {
                setPlayState(false);
            }
            ImGui::PopStyleColor(4);
            ImGui::PopID();
        }
        else {
            ImGui::PushID("sdrpp_play_btn");
            ImGui::PushStyleColor(ImGuiCol_Button, accentTint);
            ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
            if (ImGui::ImageButton(icons::PLAY, btnSize, ImVec2(0, 0), ImVec2(1, 1), btnPad, ImVec4(0, 0, 0, 0), accentHover)) {
                setPlayState(true);
            }
            ImGui::PopStyleColor(2);
            ImGui::PopID();
        }
        if (playButtonLocked && !tmpPlayState) { style::endDisabled(); }
    };

    auto drawTuningBtn = [&]() {
        bool isCenter = (tuningMode == tuner::TUNER_MODE_CENTER);
        if (isCenter) {
            ImGui::PushID("sdrpp_ena_st_btn");
            ImGui::PushStyleColor(ImGuiCol_Button, accentTint);
            ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
            if (ImGui::ImageButton(icons::CENTER_TUNING, btnSize, ImVec2(0, 0), ImVec2(1, 1), btnPad, ImVec4(0, 0, 0, 0), accentHover)) {
                tuningMode = tuner::TUNER_MODE_NORMAL;
                gui::waterfall.VFOMoveSingleClick = false;
                core::configManager.acquire();
                core::configManager.conf["centerTuning"] = false;
                core::configManager.release(true);
            }
            ImGui::PopStyleColor(2);
            ImGui::PopID();
        }
        else {
            ImGui::PushID("sdrpp_dis_st_btn");
            if (ImGui::ImageButton(icons::NORMAL_TUNING, btnSize, ImVec2(0, 0), ImVec2(1, 1), btnPad, ImVec4(0, 0, 0, 0), textCol)) {
                tuningMode = tuner::TUNER_MODE_CENTER;
                gui::waterfall.VFOMoveSingleClick = true;
                tuner::tune(tuner::TUNER_MODE_CENTER, gui::waterfall.selectedVFO, gui::freqSelect.frequency);
                core::configManager.acquire();
                core::configManager.conf["centerTuning"] = true;
                core::configManager.release(true);
            }
            ImGui::PopID();
        }
    };

    auto drawWfToggleBtn = [&]() {
        if (showWfControls) {
            ImGui::PushStyleColor(ImGuiCol_Button, accentTint);
            ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
            ImGui::PushStyleColor(ImGuiCol_Text, accentHover);
        }
        if (ImGui::Button("WF", ImVec2(fullBtnW, fullBtnW))) {
            showWfControls = !showWfControls;
        }
        if (showWfControls) {
            ImGui::PopStyleColor(3);
        }
    };

    auto drawLogoBtn = [&]() {
        ImGui::PushID("sdrpp_logo_btn");
        if (ImGui::ImageButton(icons::LOGO, btnSize, ImVec2(0, 0), ImVec2(1, 1), btnPad)) {
            showCredits = !showCredits;
        }
        ImGui::PopID();
    };

    // Handle auto-start
    if (autostart) {
        autostart = false;
        setPlayState(true);
    }

    // ===== Elevated Modern Top Bar Card =====
    float spY = ImGui::GetStyle().ItemSpacing.y;
    float snrH = std::clamp<float>(fullBtnW, 28.0f * style::uiScale, 38.0f * style::uiScale);
    float topBarH = compactLayout
        ? ((barPadY * 2.0f) + fullBtnW + spY + freqPillH + spY + std::max<float>(fullBtnW, snrH))
        : ((barPadY * 2.0f) + std::max<float>(fullBtnW, freqPillH));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, panelBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(barPadX, barPadY));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f * style::uiScale);
    ImGui::BeginChild("##androsdr_topbar", ImVec2(innerW, topBarH), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    float barInnerW = ImGui::GetContentRegionAvail().x;
    float barMaxX = ImGui::GetWindowContentRegionMax().x;

    if (compactLayout) {
        // Row 1: Menu | Play/Stop | Tuning | WF | Logo
        drawMenuBtn();
        ImGui::SameLine();
        drawPlayBtn();
        ImGui::SameLine();
        drawTuningBtn();
        ImGui::SameLine();
        drawWfToggleBtn();
        ImGui::SameLine();
        float rightLogoX = barMaxX - fullBtnW;
        if (ImGui::GetCursorPosX() < rightLogoX) {
            ImGui::SetCursorPosX(rightLogoX);
        }
        drawLogoBtn();

        // Row 2: Modern frequency pill centered
        float freqX = std::max<float>(ImGui::GetWindowContentRegionMin().x, ImGui::GetWindowContentRegionMin().x + (barInnerW - freqPillW) * 0.5f);
        ImGui::SetCursorPosX(freqX);
        gui::freqSelect.draw();

        // Row 3: Volume slider (left half) | Modern SNR meter (right half)
        float halfW = (barInnerW - sp) * 0.5f;
        float row3Y = ImGui::GetCursorPosY();
        float row3StartX = ImGui::GetCursorPosX();
        sigpath::sinkManager.showVolumeSlider(gui::waterfall.selectedVFO, "##_sdrpp_main_volume_", halfW, btnSize.x, btnPad, true);
        ImGui::SetCursorPos(ImVec2(row3StartX + halfW + sp, row3Y));
        ImGui::SNRMeter((vfo != NULL) ? gui::waterfall.selectedVFOSNR : 0, ImVec2(halfW, snrH));
    }
    else {
        // Single sleek AndroSDR landscape toolbar
        float rowH = std::max<float>(fullBtnW, freqPillH);
        float topY = ImGui::GetCursorPosY();
        float btnOffsetY = topY + ((rowH - fullBtnW) * 0.5f);
        float freqOffsetY = topY + ((rowH - freqPillH) * 0.5f);
        float snrOffsetY = topY + ((rowH - snrH) * 0.5f);

        ImGui::SetCursorPosY(btnOffsetY);
        drawMenuBtn();
        ImGui::SameLine();
        ImGui::SetCursorPosY(btnOffsetY);
        drawPlayBtn();
        ImGui::SameLine();

        float rightFixedW = (fullBtnW * 3.0f) + (sp * 2.0f);
        float leftUsed = ImGui::GetCursorPosX();
        float flexW = std::max<float>(120.0f * style::uiScale, barMaxX - leftUsed - freqPillW - rightFixedW - (sp * 3.0f));
        float volW = std::clamp<float>(flexW * 0.50f, 96.0f * style::uiScale, 200.0f * style::uiScale);
        float snrW = std::clamp<float>(flexW - volW, 96.0f * style::uiScale, 230.0f * style::uiScale);

        ImGui::SetCursorPosY(btnOffsetY);
        sigpath::sinkManager.showVolumeSlider(gui::waterfall.selectedVFO, "##_sdrpp_main_volume_", volW, btnSize.x, btnPad, true);

        ImGui::SameLine();
        ImGui::SetCursorPosY(freqOffsetY);
        gui::freqSelect.draw();

        ImGui::SameLine();
        ImGui::SetCursorPosY(snrOffsetY);
        ImGui::SNRMeter((vfo != NULL) ? gui::waterfall.selectedVFOSNR : 0, ImVec2(snrW, snrH));

        ImGui::SameLine();
        float rightX = barMaxX - rightFixedW;
        if (ImGui::GetCursorPosX() < rightX) {
            ImGui::SetCursorPosX(rightX);
        }
        ImGui::SetCursorPosY(btnOffsetY);
        drawTuningBtn();
        ImGui::SameLine();
        ImGui::SetCursorPosY(btnOffsetY);
        drawWfToggleBtn();
        ImGui::SameLine();
        ImGui::SetCursorPosY(btnOffsetY);
        drawLogoBtn();
    }

    ImGui::EndChild(); // ##androsdr_topbar

    // Lock waterfall when any modal/drawer is open
    lockWaterfallControls = showCredits || showMenu || gui::freqSelect.keypadOpen;

    // Process menu keybinds
    displaymenu::checkKeybinds();

    // ===== Full-width Waterfall + optional rounded right control rail =====
    float bodyH = std::max<float>(100.0f, ImGui::GetContentRegionAvail().y);
    float controlsW = showWfControls ? (68.0f * style::uiScale) : 0.0f;
    float wfW = std::max<float>(100.0f, innerW - controlsW - (showWfControls ? sp : 0.0f));

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::BeginChild("Waterfall", ImVec2(wfW, bodyH), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    gui::waterfall.draw();
    ImGui::EndChild();
    ImGui::PopStyleVar();

    if (showWfControls) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, panelBg);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f * style::uiScale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * style::uiScale, 6.0f * style::uiScale));
        ImGui::BeginChild("WaterfallControls", ImVec2(controlsW, bodyH), true, ImGuiWindowFlags_NoScrollbar);
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();

        float cAvailW = ImGui::GetContentRegionAvail().x;
        float btnH = std::clamp<float>(28.0f * style::uiScale, 24.0f, 36.0f * style::uiScale);

        // Quick Auto & Full pill buttons
        ImGui::PushStyleColor(ImGuiCol_Button, accentTint);
        ImGui::PushStyleColor(ImGuiCol_Border, accentBorder);
        ImGui::PushStyleColor(ImGuiCol_Text, accentHover);
        if (ImGui::Button("Auto", ImVec2(cAvailW, btnH))) {
            gui::waterfall.autoRange();
            fftMin = gui::waterfall.getFFTMin();
            fftMax = gui::waterfall.getFFTMax();
            core::configManager.acquire();
            core::configManager.conf["min"] = fftMin;
            core::configManager.conf["max"] = fftMax;
            core::configManager.release(true);
        }
        ImGui::PopStyleColor(3);
        if (ImGui::Button("Full", ImVec2(cAvailW, btnH))) {
            bw = 1.0f;
            gui::waterfall.setViewBandwidth(gui::waterfall.getBandwidth());
            gui::waterfall.setViewOffset(0.0);
        }

        // Compute dynamic slider height accounting for all 3 label pairs + vertical gaps
        float itemSpY = ImGui::GetStyle().ItemSpacing.y;
        float remainingH = std::max<float>(80.0f, ImGui::GetContentRegionAvail().y);
        float labelBlockH = (ImGui::GetTextLineHeight() * 2.0f) + (itemSpY * 3.0f);
        float perSliderH = std::clamp<float>(((remainingH + itemSpY) / 3.0f) - labelBlockH, 16.0f * style::uiScale, 150.0f * style::uiScale);
        float sliderW = std::clamp<float>(cAvailW - (8.0f * style::uiScale), 26.0f * style::uiScale, 36.0f * style::uiScale);
        float sliderX = ImGui::GetCursorPosX() + ((cAvailW - sliderW) * 0.5f);

        auto drawCenteredText = [&](const char* txt, bool muted) {
            ImVec2 tSz = ImGui::CalcTextSize(txt);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max<float>(0.0f, (cAvailW - tSz.x) * 0.5f));
            if (muted) {
                ImGui::TextDisabled("%s", txt);
            }
            else {
                ImGui::TextColored(accentHover, "%s", txt);
            }
        };

        // Zoom
        drawCenteredText("ZOOM", true);
        char valBuf[32];
        double curViewBw = gui::waterfall.getViewBandwidth();
        if (curViewBw >= 1e6) { snprintf(valBuf, sizeof(valBuf), "%.1fM", curViewBw / 1e6); }
        else if (curViewBw >= 1e3) { snprintf(valBuf, sizeof(valBuf), "%.0fk", curViewBw / 1e3); }
        else { snprintf(valBuf, sizeof(valBuf), "%.0f", curViewBw); }
        drawCenteredText(valBuf, false);
        ImGui::SetCursorPosX(sliderX);
        if (ImGui::VSliderFloat("##_7_", ImVec2(sliderW, perSliderH), &bw, 1.0f, 0.0f, "")) {
            double factor = (double)bw * (double)bw;
            double wfBw = gui::waterfall.getBandwidth();
            double delta = wfBw - 1000.0;
            double finalBw = std::min<double>(1000.0 + (factor * delta), wfBw);
            gui::waterfall.setViewBandwidth(finalBw);
            if (vfo != NULL) {
                gui::waterfall.setViewOffset(vfo->centerOffset);
            }
        }

        // Max
        drawCenteredText("MAX", true);
        snprintf(valBuf, sizeof(valBuf), "%.0f", fftMax);
        drawCenteredText(valBuf, false);
        ImGui::SetCursorPosX(sliderX);
        if (ImGui::VSliderFloat("##_8_", ImVec2(sliderW, perSliderH), &fftMax, 0.0f, -160.0f, "")) {
            fftMax = std::max<float>(fftMax, fftMin + 10.0f);
            core::configManager.acquire();
            core::configManager.conf["max"] = fftMax;
            core::configManager.release(true);
        }

        // Min
        drawCenteredText("MIN", true);
        snprintf(valBuf, sizeof(valBuf), "%.0f", fftMin);
        drawCenteredText(valBuf, false);
        ImGui::SetCursorPosX(sliderX);
        if (ImGui::VSliderFloat("##_9_", ImVec2(sliderW, perSliderH), &fftMin, 0.0f, -160.0f, "")) {
            fftMin = std::min<float>(fftMax - 10.0f, fftMin);
            core::configManager.acquire();
            core::configManager.conf["min"] = fftMin;
            core::configManager.release(true);
        }

        ImGui::EndChild();
    }

    gui::waterfall.setFFTMin(fftMin);
    gui::waterfall.setFFTMax(fftMax);
    gui::waterfall.setWaterfallMin(fftMin);
    gui::waterfall.setWaterfallMax(fftMax);

    ImGui::EndChild(); // AndroidSafeRoot

    ImGui::End(); // Main

    // ===== Modern Slide-over Left Menu Drawer =====
    if (showMenu) {
        float drawerW = compactLayout
            ? std::clamp<float>(availW * 0.84f, 240.0f * style::uiScale, 360.0f * style::uiScale)
            : std::clamp<float>(availW * 0.36f, 270.0f * style::uiScale, 420.0f * style::uiScale);

        // Backdrop scrim window drawn behind the drawer; tapping it closes the drawer
        ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(rootWinSize, ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.02f, 0.04f, 0.07f, 0.58f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGuiWindowFlags scrimFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##sdrpp_drawer_scrim", NULL, scrimFlags)) {
            if (ImGui::InvisibleButton("##androsdr_scrim_btn", rootWinSize)) {
                showMenu = false;
                core::configManager.acquire();
                core::configManager.conf["showMenu"] = false;
                core::configManager.release(true);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();

        float drawerPad = 4.0f * style::uiScale;
        ImGui::SetNextWindowPos(ImVec2(padL + drawerPad, padT + drawerPad), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(drawerW - drawerPad, availH - (drawerPad * 2.0f)), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.97f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f * style::uiScale);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * style::uiScale, 10.0f * style::uiScale));
        ImGuiWindowFlags drawerFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##sdrpp_mobile_drawer", NULL, drawerFlags)) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Andro");
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::TextColored(accentHover, "SDR");
            ImGui::SameLine();
            ImGui::TextDisabled("v" VERSION_STR);

            float closeDim = ImGui::GetFrameHeight();
            ImGui::SameLine();
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - closeDim);
            if (ImGui::Button("X##drawer_close", ImVec2(closeDim, closeDim))) {
                showMenu = false;
                core::configManager.acquire();
                core::configManager.conf["showMenu"] = false;
                core::configManager.release(true);
            }
            ImGui::Separator();

            if (gui::menu.draw(firstMenuRender)) {
                core::configManager.acquire();
                json arr = json::array();
                for (int i = 0; i < gui::menu.order.size(); i++) {
                    arr[i]["name"] = gui::menu.order[i].name;
                    arr[i]["open"] = gui::menu.order[i].open;
                }
                core::configManager.conf["menuElements"] = arr;

                for (auto [_name, inst] : core::moduleManager.instances) {
                    if (!core::configManager.conf["moduleInstances"].contains(_name)) { continue; }
                    core::configManager.conf["moduleInstances"][_name]["enabled"] = inst.instance->isEnabled();
                }

                core::configManager.release(true);
            }
            if (startedWithMenuClosed) {
                startedWithMenuClosed = false;
            }
            else {
                firstMenuRender = false;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(3);
    }

    if (showCredits) {
        credits::show();
        if (!ImGui::IsPopupOpen("Credits")) {
            showCredits = false;
        }
    }
    return;
#else

    // To Bar
    // ImGui::BeginChild("TopBarChild", ImVec2(0, 49.0f * style::uiScale), false, ImGuiWindowFlags_HorizontalScrollbar);
    ImVec2 btnSize(30 * style::uiScale, 30 * style::uiScale);
    ImGui::PushID(ImGui::GetID("sdrpp_menu_btn"));
    if (ImGui::ImageButton(icons::MENU, btnSize, ImVec2(0, 0), ImVec2(1, 1), 5, ImVec4(0, 0, 0, 0), textCol) || ImGui::IsKeyPressed(ImGuiKey_Menu, false)) {
        showMenu = !showMenu;
        core::configManager.acquire();
        core::configManager.conf["showMenu"] = showMenu;
        core::configManager.release(true);
    }
    ImGui::PopID();

    ImGui::SameLine();

    bool tmpPlaySate = playing;
    if (playButtonLocked && !tmpPlaySate) { style::beginDisabled(); }
    if (playing) {
        ImGui::PushID(ImGui::GetID("sdrpp_stop_btn"));
        if (ImGui::ImageButton(icons::STOP, btnSize, ImVec2(0, 0), ImVec2(1, 1), 5, ImVec4(0, 0, 0, 0), textCol) || ImGui::IsKeyPressed(ImGuiKey_End, false)) {
            setPlayState(false);
        }
        ImGui::PopID();
    }
    else { // TODO: Might need to check if there even is a device
        ImGui::PushID(ImGui::GetID("sdrpp_play_btn"));
        if (ImGui::ImageButton(icons::PLAY, btnSize, ImVec2(0, 0), ImVec2(1, 1), 5, ImVec4(0, 0, 0, 0), textCol) || ImGui::IsKeyPressed(ImGuiKey_End, false)) {
            setPlayState(true);
        }
        ImGui::PopID();
    }
    if (playButtonLocked && !tmpPlaySate) { style::endDisabled(); }

    // Handle auto-start
    if (autostart) {
        autostart = false;
        setPlayState(true);
    }

    ImGui::SameLine();
    float origY = ImGui::GetCursorPosY();

    sigpath::sinkManager.showVolumeSlider(gui::waterfall.selectedVFO, "##_sdrpp_main_volume_", 248 * style::uiScale, btnSize.x, 5, true);

    ImGui::SameLine();

    ImGui::SetCursorPosY(origY);
    gui::freqSelect.draw();

    ImGui::SameLine();

    ImGui::SetCursorPosY(origY);
    if (tuningMode == tuner::TUNER_MODE_CENTER) {
        ImGui::PushID(ImGui::GetID("sdrpp_ena_st_btn"));
        if (ImGui::ImageButton(icons::CENTER_TUNING, btnSize, ImVec2(0, 0), ImVec2(1, 1), 5, ImVec4(0, 0, 0, 0), textCol)) {
            tuningMode = tuner::TUNER_MODE_NORMAL;
            gui::waterfall.VFOMoveSingleClick = false;
            core::configManager.acquire();
            core::configManager.conf["centerTuning"] = false;
            core::configManager.release(true);
        }
        ImGui::PopID();
    }
    else { // TODO: Might need to check if there even is a device
        ImGui::PushID(ImGui::GetID("sdrpp_dis_st_btn"));
        if (ImGui::ImageButton(icons::NORMAL_TUNING, btnSize, ImVec2(0, 0), ImVec2(1, 1), 5, ImVec4(0, 0, 0, 0), textCol)) {
            tuningMode = tuner::TUNER_MODE_CENTER;
            gui::waterfall.VFOMoveSingleClick = true;
            tuner::tune(tuner::TUNER_MODE_CENTER, gui::waterfall.selectedVFO, gui::freqSelect.frequency);
            core::configManager.acquire();
            core::configManager.conf["centerTuning"] = true;
            core::configManager.release(true);
        }
        ImGui::PopID();
    }

    ImGui::SameLine();

    int snrOffset = 87.0f * style::uiScale;
    int snrWidth = std::clamp<int>(ImGui::GetWindowSize().x - ImGui::GetCursorPosX() - snrOffset, 100.0f * style::uiScale, 300.0f * style::uiScale);
    int snrPos = std::max<int>(ImGui::GetWindowSize().x - (snrWidth + snrOffset), ImGui::GetCursorPosX());

    ImGui::SetCursorPosX(snrPos);
    ImGui::SetCursorPosY(origY + (5.0f * style::uiScale));
    ImGui::SetNextItemWidth(snrWidth);
    ImGui::SNRMeter((vfo != NULL) ? gui::waterfall.selectedVFOSNR : 0);

    // Note: this is what makes the vertical size correct, needs to be fixed
    ImGui::SameLine();

    // ImGui::EndChild();

    // Logo button
    ImGui::SetCursorPosX(ImGui::GetWindowSize().x - (48 * style::uiScale));
    ImGui::SetCursorPosY(10.0f * style::uiScale);
    if (ImGui::ImageButton(icons::LOGO, ImVec2(32 * style::uiScale, 32 * style::uiScale), ImVec2(0, 0), ImVec2(1, 1), 0)) {
        showCredits = true;
    }
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        showCredits = false;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        showCredits = false;
    }

    // Reset waterfall lock
    lockWaterfallControls = showCredits;

    // Handle menu resize
    ImVec2 winSize = ImGui::GetWindowSize();
    ImVec2 mousePos = ImGui::GetMousePos();
    if (!lockWaterfallControls && showMenu) {
        float curY = ImGui::GetCursorPosY();
        bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (grabbingMenu) {
            newWidth = mousePos.x;
            newWidth = std::clamp<float>(newWidth, 250, winSize.x - 250);
            ImGui::GetForegroundDrawList()->AddLine(ImVec2(newWidth, curY), ImVec2(newWidth, winSize.y - 10), ImGui::GetColorU32(ImGuiCol_SeparatorActive));
        }
        if (mousePos.x >= newWidth - (2.0f * style::uiScale) && mousePos.x <= newWidth + (2.0f * style::uiScale) && mousePos.y > curY) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            if (click) {
                grabbingMenu = true;
            }
        }
        else {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
        }
        if (!down && grabbingMenu) {
            grabbingMenu = false;
            menuWidth = newWidth;
            core::configManager.acquire();
            core::configManager.conf["menuWidth"] = menuWidth;
            core::configManager.release(true);
        }
    }

    // Process menu keybinds
    displaymenu::checkKeybinds();

    // Left Column
    if (showMenu) {
        ImGui::Columns(3, "WindowColumns", false);
        ImGui::SetColumnWidth(0, menuWidth);
        ImGui::SetColumnWidth(1, std::max<int>(winSize.x - menuWidth - (60.0f * style::uiScale), 100.0f * style::uiScale));
        ImGui::SetColumnWidth(2, 60.0f * style::uiScale);
        ImGui::BeginChild("Left Column");

        if (gui::menu.draw(firstMenuRender)) {
            core::configManager.acquire();
            json arr = json::array();
            for (int i = 0; i < gui::menu.order.size(); i++) {
                arr[i]["name"] = gui::menu.order[i].name;
                arr[i]["open"] = gui::menu.order[i].open;
            }
            core::configManager.conf["menuElements"] = arr;

            // Update enabled and disabled modules
            for (auto [_name, inst] : core::moduleManager.instances) {
                if (!core::configManager.conf["moduleInstances"].contains(_name)) { continue; }
                core::configManager.conf["moduleInstances"][_name]["enabled"] = inst.instance->isEnabled();
            }

            core::configManager.release(true);
        }
        if (startedWithMenuClosed) {
            startedWithMenuClosed = false;
        }
        else {
            firstMenuRender = false;
        }

        if (ImGui::CollapsingHeader("Debug")) {
            ImGui::Text("Frame time: %.3f ms/frame", ImGui::GetIO().DeltaTime * 1000.0f);
            ImGui::Text("Framerate: %.1f FPS", ImGui::GetIO().Framerate);
            ImGui::Text("Center Frequency: %.0f Hz", gui::waterfall.getCenterFrequency());
            ImGui::Text("Source name: %s", sourceName.c_str());
            ImGui::Checkbox("Show demo window", &demoWindow);
            ImGui::Text("ImGui version: %s", ImGui::GetVersion());

            // ImGui::Checkbox("Bypass buffering", &sigpath::iqFrontEnd.inputBuffer.bypass);

            // ImGui::Text("Buffering: %d", (sigpath::iqFrontEnd.inputBuffer.writeCur - sigpath::iqFrontEnd.inputBuffer.readCur + 32) % 32);

            if (ImGui::Button("Test Bug")) {
                flog::error("Will this make the software crash?");
            }

            if (ImGui::Button("Testing something")) {
                gui::menu.order[0].open = true;
                firstMenuRender = true;
            }

            ImGui::Checkbox("WF Single Click", &gui::waterfall.VFOMoveSingleClick);
            ImGui::Checkbox("Lock Menu Order", &gui::menu.locked);

            ImGui::Spacing();
        }

        ImGui::EndChild();
    }
    else {
        // When hiding the menu bar
        ImGui::Columns(3, "WindowColumns", false);
        ImGui::SetColumnWidth(0, 8 * style::uiScale);
        ImGui::SetColumnWidth(1, winSize.x - ((8 + 60) * style::uiScale));
        ImGui::SetColumnWidth(2, 60.0f * style::uiScale);
    }

    // Right Column
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::NextColumn();
    ImGui::PopStyleVar();

    ImGui::BeginChild("Waterfall");

    gui::waterfall.draw();

    ImGui::EndChild();

    if (!lockWaterfallControls) {
        // Handle arrow keys
        if (vfo != NULL && (gui::waterfall.mouseInFFT || gui::waterfall.mouseInWaterfall)) {
            bool freqChanged = false;
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && !gui::freqSelect.digitHovered) {
                double nfreq = gui::waterfall.getCenterFrequency() + vfo->generalOffset - vfo->snapInterval;
                nfreq = roundl(nfreq / vfo->snapInterval) * vfo->snapInterval;
                tuner::tune(tuningMode, gui::waterfall.selectedVFO, nfreq);
                freqChanged = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && !gui::freqSelect.digitHovered) {
                double nfreq = gui::waterfall.getCenterFrequency() + vfo->generalOffset + vfo->snapInterval;
                nfreq = roundl(nfreq / vfo->snapInterval) * vfo->snapInterval;
                tuner::tune(tuningMode, gui::waterfall.selectedVFO, nfreq);
                freqChanged = true;
            }
            if (freqChanged) {
                core::configManager.acquire();
                core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
                if (vfo != NULL) {
                    core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
                }
                core::configManager.release(true);
            }
        }

        // Handle scrollwheel
        int wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0 && (gui::waterfall.mouseInFFT || gui::waterfall.mouseInWaterfall)) {
            double nfreq;
            if (vfo != NULL) {
                // Select factor depending on modifier keys
                double interval;
                if (ImGui::IsKeyDown(ImGuiKey_LeftShift)) {
                    interval = vfo->snapInterval * 10.0;
                }
                else if (ImGui::IsKeyDown(ImGuiKey_LeftAlt)) {
                    interval = vfo->snapInterval * 0.1;
                }
                else {
                    interval = vfo->snapInterval;
                }

                nfreq = gui::waterfall.getCenterFrequency() + vfo->generalOffset + (interval * wheel);
                nfreq = roundl(nfreq / interval) * interval;
            }
            else {
                nfreq = gui::waterfall.getCenterFrequency() - (gui::waterfall.getViewBandwidth() * wheel / 20.0);
            }
            tuner::tune(tuningMode, gui::waterfall.selectedVFO, nfreq);
            gui::freqSelect.setFrequency(nfreq);
            core::configManager.acquire();
            core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
            if (vfo != NULL) {
                core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
            }
            core::configManager.release(true);
        }
    }

    ImGui::NextColumn();
    ImGui::BeginChild("WaterfallControls");

    ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - (ImGui::CalcTextSize("Zoom").x / 2.0));
    ImGui::TextUnformatted("Zoom");
    ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - 10 * style::uiScale);
    ImVec2 wfSliderSize(20.0 * style::uiScale, 150.0 * style::uiScale);
    if (ImGui::VSliderFloat("##_7_", wfSliderSize, &bw, 1.0, 0.0, "")) {
        double factor = (double)bw * (double)bw;

        // Map 0.0 -> 1.0 to 1000.0 -> bandwidth
        double wfBw = gui::waterfall.getBandwidth();
        double delta = wfBw - 1000.0;
        double finalBw = std::min<double>(1000.0 + (factor * delta), wfBw);

        gui::waterfall.setViewBandwidth(finalBw);
        if (vfo != NULL) {
            gui::waterfall.setViewOffset(vfo->centerOffset); // center vfo on screen
        }
    }

    ImGui::NewLine();

    ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - (ImGui::CalcTextSize("Max").x / 2.0));
    ImGui::TextUnformatted("Max");
    ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - 10 * style::uiScale);
    if (ImGui::VSliderFloat("##_8_", wfSliderSize, &fftMax, 0.0, -160.0f, "")) {
        fftMax = std::max<float>(fftMax, fftMin + 10);
        core::configManager.acquire();
        core::configManager.conf["max"] = fftMax;
        core::configManager.release(true);
    }

    ImGui::NewLine();

    ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - (ImGui::CalcTextSize("Min").x / 2.0));
    ImGui::TextUnformatted("Min");
    ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - 10 * style::uiScale);
    ImGui::SetItemUsingMouseWheel();
    if (ImGui::VSliderFloat("##_9_", wfSliderSize, &fftMin, 0.0, -160.0f, "")) {
        fftMin = std::min<float>(fftMax - 10, fftMin);
        core::configManager.acquire();
        core::configManager.conf["min"] = fftMin;
        core::configManager.release(true);
    }

    ImGui::EndChild();

    gui::waterfall.setFFTMin(fftMin);
    gui::waterfall.setFFTMax(fftMax);
    gui::waterfall.setWaterfallMin(fftMin);
    gui::waterfall.setWaterfallMax(fftMax);

    ImGui::End();

    if (showCredits) {
        credits::show();
        if (!ImGui::IsPopupOpen("Credits")) {
            showCredits = false;
        }
    }

    if (demoWindow) {
        ImGui::ShowDemoWindow();
    }
#endif
}

void MainWindow::setPlayState(bool _playing) {
    if (_playing == playing) { return; }
    if (_playing) {
        sigpath::iqFrontEnd.flushInputBuffer();
        sigpath::sourceManager.start();
        sigpath::sourceManager.tune(gui::waterfall.getCenterFrequency());
        playing = true;
        onPlayStateChange.emit(true);
    }
    else {
        playing = false;
        onPlayStateChange.emit(false);
        sigpath::sourceManager.stop();
        sigpath::iqFrontEnd.flushInputBuffer();
    }
}

void MainWindow::setViewBandwidthSlider(float bandwidth) {
    bw = bandwidth;
}

bool MainWindow::sdrIsRunning() {
    return playing;
}

bool MainWindow::isPlaying() {
    return playing;
}

void MainWindow::setFirstMenuRender() {
    firstMenuRender = true;
}