#include <backend.h>
#include "android_backend.h"
#include <core.h>
#include <gui/gui.h>
#include "imgui.h"
#include "imgui_impl_android.h"
#include "imgui_impl_opengl3.h"
#include <android/log.h>
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdint.h>
#include <gui/icons.h>
#include <gui/style.h>
#include <gui/menus/theme.h>
#include <filesystem>

// Credit to the ImGui android OpenGL3 example for a lot of this code!

namespace backend {
    struct android_app* app = NULL;
    EGLDisplay _EglDisplay = EGL_NO_DISPLAY;
    EGLSurface _EglSurface = EGL_NO_SURFACE;
    EGLContext _EglContext = EGL_NO_CONTEXT;
    bool _Initialized = false;
    char _LogTag[] = "AndroSDR";
    bool initialized = false;
    bool pauseRendering = false;
    bool exited = false;
    bool wantTextInputLast = false;
    ANativeWindow* _AcquiredWindow = NULL;
    TouchState touchState;
    static std::string clipboardBuffer;

    struct JniScope {
        JNIEnv* env = NULL;
        bool attached = false;
        jclass activityClass = NULL;

        JniScope() {
            if (!app || !app->activity || !app->activity->vm || !app->activity->clazz) { return; }
            JavaVM* vm = app->activity->vm;
            jint res = vm->GetEnv((void**)&env, JNI_VERSION_1_6);
            if (res == JNI_EDETACHED) {
                if (vm->AttachCurrentThread(&env, NULL) == JNI_OK) {
                    attached = true;
                }
                else {
                    env = NULL;
                    return;
                }
            }
            else if (res != JNI_OK) {
                env = NULL;
                return;
            }
            activityClass = env->GetObjectClass(app->activity->clazz);
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                activityClass = NULL;
            }
        }

        ~JniScope() {
            if (env) {
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                }
                if (activityClass) {
                    env->DeleteLocalRef(activityClass);
                }
            }
            if (attached && app && app->activity && app->activity->vm) {
                app->activity->vm->DetachCurrentThread();
            }
        }

        bool clearException() {
            if (env && env->ExceptionCheck()) {
                env->ExceptionClear();
                return true;
            }
            return false;
        }

        bool valid() const { return env != NULL && activityClass != NULL; }
    };

    // Forward declaration
    int ShowSoftKeyboardInput();
    int HideSoftKeyboardInput();
    int PollUnicodeChars();

    void doPartialInit() {
        std::string root = (std::string)core::args["root"];
        if (backend::init(root + "/res") < 0) {
            pauseRendering = true;
            return;
        }
        style::loadFonts(root + "/res"); // TODO: Don't hardcode, use config
        icons::load(root + "/res");
        thememenu::applyTheme();
        ImGui::GetStyle().ScaleAllSizes(style::uiScale);
        style::applyTouchStyle();
        wantTextInputLast = false;
        gui::mainWindow.setFirstMenuRender();
    }

    void handleAppCmd(struct android_app* app, int32_t appCmd) {
        switch (appCmd) {
        case APP_CMD_SAVE_STATE:
            flog::warn("APP_CMD_SAVE_STATE");
            break;
        case APP_CMD_INIT_WINDOW:
            flog::warn("APP_CMD_INIT_WINDOW");
            if (pauseRendering && !exited) {
                pauseRendering = false;
                doPartialInit();
            }
            exited = false;
            break;
        case APP_CMD_TERM_WINDOW:
            flog::warn("APP_CMD_TERM_WINDOW");
            if (!pauseRendering) {
                pauseRendering = true;
                backend::end();
            }
            break;
        case APP_CMD_GAINED_FOCUS:
            flog::warn("APP_CMD_GAINED_FOCUS");
            break;
        case APP_CMD_LOST_FOCUS:
            flog::warn("APP_CMD_LOST_FOCUS");
            break;
        }
    }

    int32_t handleInputEvent(struct android_app* app, AInputEvent* inputEvent) {
        return ImGui_ImplAndroid_HandleInputEvent(inputEvent);
    }

    int aquireWindow() {
        while (!app->window) {
            flog::warn("Waiting on the shitty window thing"); std::this_thread::sleep_for(std::chrono::milliseconds(30));
            int out_events;
            struct android_poll_source* out_data;

            while (ALooper_pollAll(0, NULL, &out_events, (void**)&out_data) >= 0) {
                // Process one event
                if (out_data != NULL) { out_data->process(app, out_data); }

                // Exit the app by returning from within the infinite loop
                if (app->destroyRequested != 0) {
                    return -1;
                }
            }
        }
        ANativeWindow_acquire(app->window);
        _AcquiredWindow = app->window;
        return 0;
    }

    int init(std::string resDir) {
        flog::warn("Backend init");

        // Get window
        if (aquireWindow() < 0) {
            return -1;
        }

        // EGL Init
        {
            _EglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
            if (_EglDisplay == EGL_NO_DISPLAY) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglGetDisplay(EGL_DEFAULT_DISPLAY) returned EGL_NO_DISPLAY");
                return -1;
            }

            if (eglInitialize(_EglDisplay, 0, 0) != EGL_TRUE) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglInitialize() returned with an error");
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }

            const EGLint egl_attributes[] = { EGL_BLUE_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE };
            EGLint num_configs = 0;
            if (eglChooseConfig(_EglDisplay, egl_attributes, nullptr, 0, &num_configs) != EGL_TRUE) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglChooseConfig() returned with an error");
                eglTerminate(_EglDisplay);
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }
            if (num_configs == 0) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglChooseConfig() returned 0 matching config");
                eglTerminate(_EglDisplay);
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }

            // Get the first matching config
            EGLConfig egl_config;
            if (eglChooseConfig(_EglDisplay, egl_attributes, &egl_config, 1, &num_configs) != EGL_TRUE || num_configs == 0) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglChooseConfig() failed to select config");
                eglTerminate(_EglDisplay);
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }
            EGLint egl_format = 0;
            eglGetConfigAttrib(_EglDisplay, egl_config, EGL_NATIVE_VISUAL_ID, &egl_format);
            ANativeWindow_setBuffersGeometry(_AcquiredWindow, 0, 0, egl_format);

            const EGLint egl_context_attributes[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
            _EglContext = eglCreateContext(_EglDisplay, egl_config, EGL_NO_CONTEXT, egl_context_attributes);

            if (_EglContext == EGL_NO_CONTEXT) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglCreateContext() returned EGL_NO_CONTEXT");
                eglTerminate(_EglDisplay);
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }

            _EglSurface = eglCreateWindowSurface(_EglDisplay, egl_config, _AcquiredWindow, NULL);
            if (_EglSurface == EGL_NO_SURFACE) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglCreateWindowSurface() returned EGL_NO_SURFACE");
                eglDestroyContext(_EglDisplay, _EglContext);
                _EglContext = EGL_NO_CONTEXT;
                eglTerminate(_EglDisplay);
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }
            if (eglMakeCurrent(_EglDisplay, _EglSurface, _EglSurface, _EglContext) != EGL_TRUE) {
                __android_log_print(ANDROID_LOG_ERROR, _LogTag, "%s", "eglMakeCurrent() failed");
                eglDestroySurface(_EglDisplay, _EglSurface);
                eglDestroyContext(_EglDisplay, _EglContext);
                _EglSurface = EGL_NO_SURFACE;
                _EglContext = EGL_NO_CONTEXT;
                eglTerminate(_EglDisplay);
                _EglDisplay = EGL_NO_DISPLAY;
                return -1;
            }
        }

        // Setup Dear ImGui context
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        (void)io;

        // Disable loading/saving of .ini file from disk.
        // FIXME: Consider using LoadIniSettingsFromMemory() / SaveIniSettingsToMemory() to save in appropriate location for Android.
        io.IniFilename = NULL;

        // Tell ImGui this is a real touch screen (disables mouse hover assumptions)
        io.ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;

        // Wire Android clipboard
        io.GetClipboardTextFn = backend::getClipboardText;
        io.SetClipboardTextFn = backend::setClipboardText;
        io.ClipboardUserData = NULL;

        // Setup Platform/Renderer backends
        ImGui_ImplAndroid_Init(_AcquiredWindow);
        ImGui_ImplOpenGL3_Init("#version 300 es");

        return 0;
    }

    void beginFrame() {
        // Start the Dear ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplAndroid_NewFrame();
        ImGui::NewFrame();
    }

    void render(bool vsync) {
        // Rendering
        ImGui::Render();
        auto dSize = ImGui::GetIO().DisplaySize;
        if (dSize.x > 0.0f && dSize.y > 0.0f) {
            glViewport(0, 0, (GLsizei)dSize.x, (GLsizei)dSize.y);
        }
        glClearColor(gui::themeManager.clearColor.x, gui::themeManager.clearColor.y, gui::themeManager.clearColor.z, gui::themeManager.clearColor.w);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        eglSwapBuffers(_EglDisplay, _EglSurface);
    }

    // No screen pos to detect
    void getMouseScreenPos(double& x, double& y) { x = 0; y = 0; }
    void setMouseScreenPos(double x, double y) {}

    int renderLoop() {
        while (true) {
            int out_events;
            struct android_poll_source* out_data;

            while (ALooper_pollAll(0, NULL, &out_events, (void**)&out_data) >= 0) {
                // Process one event
                if (out_data != NULL) { out_data->process(app, out_data); }

                // Exit the app by returning from within the infinite loop
                if (app->destroyRequested != 0) {
                    flog::warn("ASKED TO EXIT");
                    exited = true;

                    // Stop SDR
                    gui::mainWindow.setPlayState(false);
                    return 0;
                }
            }

            if (_EglDisplay == EGL_NO_DISPLAY) {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                continue;
            }

            if (!pauseRendering && ImGui::GetCurrentContext() != NULL) {
                // Initiate a new frame
                ImGuiIO& io = ImGui::GetIO();

                // Poll Unicode characters via JNI only when text input is active
                if (io.WantTextInput) {
                    PollUnicodeChars();
                }

                // Open or close on-screen (soft) keyboard when Dear ImGui text focus changes
                if (io.WantTextInput && !wantTextInputLast) {
                    ShowSoftKeyboardInput();
                }
                else if (!io.WantTextInput && wantTextInputLast) {
                    HideSoftKeyboardInput();
                }
                wantTextInputLast = io.WantTextInput;

                // Render (beginFrame updates io.DisplaySize for the current window size)
                beginFrame();
                auto dsize = io.DisplaySize;

                if (dsize.x > 0 && dsize.y > 0) {
                    ImGui::SetNextWindowPos(ImVec2(0, 0));
                    ImGui::SetNextWindowSize(ImVec2(dsize.x, dsize.y));
                    gui::mainWindow.draw();
                }
                render();

                // Clear per-frame one-shot touch gesture deltas after all widgets consumed them
                touchState.pinchScaleDelta = 1.0f;
                touchState.twoFingerPanDeltaX = 0.0f;
                touchState.singleTapReleased = false;
                touchState.doubleTapDetected = false;
                touchState.touchCancelled = false;
            }
            else {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            }
        }

        return 0;
    }

    int end() {
        wantTextInputLast = false;

        // Cleanup ImGui if context is active
        if (ImGui::GetCurrentContext() != NULL) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplAndroid_Shutdown();
            ImGui::DestroyContext();
        }

        // Destroy all EGL objects
        if (_EglDisplay != EGL_NO_DISPLAY) {
            eglMakeCurrent(_EglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (_EglContext != EGL_NO_CONTEXT) { eglDestroyContext(_EglDisplay, _EglContext); }
            if (_EglSurface != EGL_NO_SURFACE) { eglDestroySurface(_EglDisplay, _EglSurface); }
            eglTerminate(_EglDisplay);
        }

        _EglDisplay = EGL_NO_DISPLAY;
        _EglContext = EGL_NO_CONTEXT;
        _EglSurface = EGL_NO_SURFACE;

        if (_AcquiredWindow != NULL) {
            ANativeWindow_release(_AcquiredWindow);
            _AcquiredWindow = NULL;
        }

        return 0;
    }

    int ShowSoftKeyboardInput() {
        JniScope jni;
        if (!jni.valid()) { return -1; }
        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "showSoftInput", "()V");
        if (jni.clearException() || !method_id) { return -2; }
        jni.env->CallVoidMethod(app->activity->clazz, method_id);
        return jni.clearException() ? -3 : 0;
    }

    int HideSoftKeyboardInput() {
        JniScope jni;
        if (!jni.valid()) { return -1; }
        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "hideSoftInput", "()V");
        if (jni.clearException() || !method_id) { return -2; }
        jni.env->CallVoidMethod(app->activity->clazz, method_id);
        return jni.clearException() ? -3 : 0;
    }

    float getDisplayDensity() {
        JniScope jni;
        if (!jni.valid()) { return 2.5f; }
        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "getDisplayDensity", "()F");
        if (jni.clearException() || !method_id) { return 2.5f; }
        float density = jni.env->CallFloatMethod(app->activity->clazz, method_id);
        if (jni.clearException() || density < 1.0f || density > 6.0f) { return 2.5f; }
        return density;
    }

    void getSafeInsets(int& left, int& top, int& right, int& bottom) {
        left = top = right = bottom = 0;
        JniScope jni;
        if (!jni.valid()) { return; }
        jmethodID mLeft = jni.env->GetMethodID(jni.activityClass, "getSafeInsetLeft", "()I");
        if (jni.clearException()) { mLeft = NULL; }
        jmethodID mTop = jni.env->GetMethodID(jni.activityClass, "getSafeInsetTop", "()I");
        if (jni.clearException()) { mTop = NULL; }
        jmethodID mRight = jni.env->GetMethodID(jni.activityClass, "getSafeInsetRight", "()I");
        if (jni.clearException()) { mRight = NULL; }
        jmethodID mBottom = jni.env->GetMethodID(jni.activityClass, "getSafeInsetBottom", "()I");
        if (jni.clearException()) { mBottom = NULL; }
        if (mLeft) { int v = jni.env->CallIntMethod(app->activity->clazz, mLeft); if (!jni.clearException()) { left = v; } }
        if (mTop) { int v = jni.env->CallIntMethod(app->activity->clazz, mTop); if (!jni.clearException()) { top = v; } }
        if (mRight) { int v = jni.env->CallIntMethod(app->activity->clazz, mRight); if (!jni.clearException()) { right = v; } }
        if (mBottom) { int v = jni.env->CallIntMethod(app->activity->clazz, mBottom); if (!jni.clearException()) { bottom = v; } }
    }

    const char* getClipboardText(void* userData) {
        (void)userData;
        clipboardBuffer.clear();
        JniScope jni;
        if (!jni.valid()) { return clipboardBuffer.c_str(); }
        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "getClipboardText", "()Ljava/lang/String;");
        if (jni.clearException() || !method_id) { return clipboardBuffer.c_str(); }
        jstring jstr = (jstring)jni.env->CallObjectMethod(app->activity->clazz, method_id);
        if (!jni.clearException() && jstr) {
            const char* utf = jni.env->GetStringUTFChars(jstr, NULL);
            if (utf) {
                clipboardBuffer = utf;
                jni.env->ReleaseStringUTFChars(jstr, utf);
            }
            jni.env->DeleteLocalRef(jstr);
        }
        return clipboardBuffer.c_str();
    }

    void setClipboardText(void* userData, const char* text) {
        (void)userData;
        if (!text) { return; }
        JniScope jni;
        if (!jni.valid()) { return; }
        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "setClipboardText", "(Ljava/lang/String;)V");
        if (jni.clearException() || !method_id) { return; }
        jstring jstr = jni.env->NewStringUTF(text);
        if (!jni.clearException() && jstr) {
            jni.env->CallVoidMethod(app->activity->clazz, method_id, jstr);
            jni.clearException();
            jni.env->DeleteLocalRef(jstr);
        }
    }

    int getDeviceFD(int& vid, int& pid, const std::vector<DevVIDPID>& allowedVidPids) {
        int fd = -1;
        {
            JniScope jni;
            if (!jni.valid()) { return -1; }

            jfieldID fd_field_id = jni.env->GetFieldID(jni.activityClass, "SDR_FD", "I");
            jfieldID vid_field_id = jni.env->GetFieldID(jni.activityClass, "SDR_VID", "I");
            jfieldID pid_field_id = jni.env->GetFieldID(jni.activityClass, "SDR_PID", "I");

            if (jni.clearException() || !fd_field_id || !vid_field_id || !pid_field_id) {
                return -1;
            }

            fd = jni.env->GetIntField(app->activity->clazz, fd_field_id);
            vid = jni.env->GetIntField(app->activity->clazz, vid_field_id);
            pid = jni.env->GetIntField(app->activity->clazz, pid_field_id);
            if (jni.clearException()) { return -1; }
        }

        // If no vid/pid was given, just return successfully
        if (allowedVidPids.empty()) {
            return fd;
        }

        // Otherwise, check that the vid/pid combo is allowed
        for (auto const& vp : allowedVidPids) {
            if (vp.vid != vid || vp.pid != pid) { continue; }
            return fd;
        }

        return -1;
    }

    // Unfortunately, the native KeyEvent implementation has no getUnicodeChar() function.
    // Therefore, we implement the processing of KeyEvents in MainActivity.kt and poll
    // the resulting Unicode characters here via JNI and send them to Dear ImGui.
    int PollUnicodeChars() {
        JniScope jni;
        if (!jni.valid()) { return -1; }
        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "pollUnicodeChar", "()I");
        if (jni.clearException() || method_id == NULL) { return -2; }

        // Send the actual characters to Dear ImGui
        ImGuiIO& io = ImGui::GetIO();
        jint unicode_character;
        while ((unicode_character = jni.env->CallIntMethod(app->activity->clazz, method_id)) != 0) {
            if (jni.clearException()) { return -3; }
            io.AddInputCharacter(unicode_character);
        }
        return 0;
    }

    std::string getAppFilesDir() {
        JniScope jni;
        if (!jni.valid()) {
            throw std::runtime_error("Could not get JNI environment or MainActivity class");
        }

        jmethodID method_id = jni.env->GetMethodID(jni.activityClass, "getAppDir", "()Ljava/lang/String;");
        if (jni.clearException() || method_id == NULL) {
            throw std::runtime_error("Could not get getAppDir method ID");
        }

        jstring jstr = (jstring)jni.env->CallObjectMethod(app->activity->clazz, method_id);
        if (jni.clearException() || jstr == NULL) {
            throw std::runtime_error("getAppDir returned null or threw an exception");
        }

        const char* _str = jni.env->GetStringUTFChars(jstr, NULL);
        if (_str == NULL) {
            jni.env->DeleteLocalRef(jstr);
            throw std::runtime_error("Could not read app directory string");
        }
        std::string str(_str);
        jni.env->ReleaseStringUTFChars(jstr, _str);
        jni.env->DeleteLocalRef(jstr);

        return str;
    }

    const std::vector<DevVIDPID> AIRSPY_VIDPIDS = {
        { 0x1d50, 0x60a1 }
    };

    const std::vector<DevVIDPID> AIRSPYHF_VIDPIDS = {
        { 0x03EB, 0x800C }
    };

    const std::vector<DevVIDPID> HACKRF_VIDPIDS = {
        { 0x1d50, 0x604b },
        { 0x1d50, 0x6089 },
        { 0x1d50, 0xcc15 }
    };

    const std::vector<DevVIDPID> HYDRASDR_VIDPIDS = {
        { 0x1d50, 0x60a1 },
        { 0x38af, 0x0001 }
    };

    const std::vector<DevVIDPID> RTL_SDR_VIDPIDS = {
        { 0x0bda, 0x2832 },
        { 0x0bda, 0x2838 },
        { 0x0413, 0x6680 },
        { 0x0413, 0x6f0f },
        { 0x0458, 0x707f },
        { 0x0ccd, 0x00a9 },
        { 0x0ccd, 0x00b3 },
        { 0x0ccd, 0x00b4 },
        { 0x0ccd, 0x00b5 },
        { 0x0ccd, 0x00b7 },
        { 0x0ccd, 0x00b8 },
        { 0x0ccd, 0x00b9 },
        { 0x0ccd, 0x00c0 },
        { 0x0ccd, 0x00c6 },
        { 0x0ccd, 0x00d3 },
        { 0x0ccd, 0x00d7 },
        { 0x0ccd, 0x00e0 },
        { 0x1554, 0x5020 },
        { 0x15f4, 0x0131 },
        { 0x15f4, 0x0133 },
        { 0x185b, 0x0620 },
        { 0x185b, 0x0650 },
        { 0x185b, 0x0680 },
        { 0x1b80, 0xd393 },
        { 0x1b80, 0xd394 },
        { 0x1b80, 0xd395 },
        { 0x1b80, 0xd397 },
        { 0x1b80, 0xd398 },
        { 0x1b80, 0xd39d },
        { 0x1b80, 0xd3a4 },
        { 0x1b80, 0xd3a8 },
        { 0x1b80, 0xd3af },
        { 0x1b80, 0xd3b0 },
        { 0x1d19, 0x1101 },
        { 0x1d19, 0x1102 },
        { 0x1d19, 0x1103 },
        { 0x1d19, 0x1104 },
        { 0x1f4d, 0xa803 },
        { 0x1f4d, 0xb803 },
        { 0x1f4d, 0xc803 },
        { 0x1f4d, 0xd286 },
        { 0x1f4d, 0xd803 }
    };
}

extern "C" {
    void android_main(struct android_app* app) {
        // Save app instance
        app->onAppCmd = backend::handleAppCmd;
        app->onInputEvent = backend::handleInputEvent;
        backend::app = app;

        // Check if this is the first time we run or not
        if (backend::initialized) {
            flog::warn("android_main called again");
            backend::doPartialInit();
            backend::pauseRendering = false;
            backend::renderLoop();
            return;
        }
        backend::initialized = true;

        // Grab files dir
        std::string appdir = backend::getAppFilesDir();

        // Call main
        char* rootpath = new char[appdir.size() + 1];
        strcpy(rootpath, appdir.c_str());
        char arg0[] = "";
        char arg1[] = "-r";
        char* dummy[] = { arg0, arg1, rootpath };
        sdrpp_main(3, dummy);
    }
}