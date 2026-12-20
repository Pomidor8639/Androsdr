#pragma once
#include <vector>
#include <stdint.h>

namespace backend {
    struct DevVIDPID {
        uint16_t vid;
        uint16_t pid;
    };

    struct TouchState {
        bool pinchActive = false;
        float pinchScaleDelta = 1.0f;
        float pinchCenterX = 0.0f;
        float twoFingerPanDeltaX = 0.0f;
        int activePointers = 0;
        bool singleTapReleased = false;
        bool doubleTapDetected = false;
        float lastTapX = 0.0f;
        float lastTapY = 0.0f;
        bool touchDown = false;
        bool touchCancelled = false;
    };

    extern TouchState touchState;

    extern const std::vector<DevVIDPID> AIRSPY_VIDPIDS;
    extern const std::vector<DevVIDPID> AIRSPYHF_VIDPIDS;
    extern const std::vector<DevVIDPID> HACKRF_VIDPIDS;
    extern const std::vector<DevVIDPID> HYDRASDR_VIDPIDS;
    extern const std::vector<DevVIDPID> RTL_SDR_VIDPIDS;

    int getDeviceFD(int& vid, int& pid, const std::vector<DevVIDPID>& allowedVidPids);
    float getDisplayDensity();
    void getSafeInsets(int& left, int& top, int& right, int& bottom);
    const char* getClipboardText(void* userData);
    void setClipboardText(void* userData, const char* text);
}