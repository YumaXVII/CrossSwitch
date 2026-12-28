constexpr UINT reopenMessage = WM_APP + 9;
bool frozenForGesture;
void endTracking() {
    if (gestureHud && GetCapture() == gestureHud)
        ReleaseCapture();
    discardBackdrop();
    if (gestureHud)
        ShowWindow(gestureHud, SW_HIDE);
    KillTimer(window, 1);
    tracking = false;
    if (rawMotion) {
        RAWINPUTDEVICE devices[] = {{1, 2, RIDEV_REMOVE, nullptr}, {1, 6, RIDEV_REMOVE, nullptr}};
        RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
        rawMotion = false;
    }
}
void closeMenu() {
    if (session.mode == Mode::idle)
        return;
    session.mode = Mode::idle;
    endTracking();
    releaseFrame();
    if (frozenForGesture) {
        frozenForGesture = false;
        restoreBox();
    }
}
void beginMenu(Mode mode) {
    session.begin(mode, mapping);
    for (int i = 0; i < 4; i++)
        sessionApps[i] = apps[i];
}
void openClickMenu(Mode mode = Mode::click) {
    if (overlay || !IsWindowEnabled(window))
        return;
    closeMenu();
    if (mode == Mode::click)
        ShowWindow(window, SW_HIDE);
    if (!GetCursorPos(&origin))
        return;
    beginMenu(mode);
    if (!openGesture()) {
        closeMenu();
        showSettings();
    }
}
void beginTracking() {
    if (tracking || overlay || !IsWindowEnabled(window))
        return;
    bool testing = session.mode == Mode::preview;
    closeMenu();
    if (!GetCursorPos(&origin))
        return;
    beginMenu(testing ? Mode::preview : Mode::hold);
    receivedRelativeMotion = false;
    motionX = motionY = 0;
    RAWINPUTDEVICE devices[] = {{1, 2, RIDEV_INPUTSINK, window}, {1, 6, RIDEV_INPUTSINK, window}};
    rawMotion = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    const auto textAction = [](int action) { return action == translateArea || action == copyArea; };
    if (!testing && std::any_of(std::begin(session.bindings), std::end(session.bindings), textAction)) {
        // Freeze hover tooltips before pointer movement and before the gesture HUD is visible.
        selecting = true;
        frozenForGesture = true;
        const bool boxVisible = box && IsWindowVisible(box);
        const bool visualVisible = hideVisualTranslation();
        if (boxVisible) {
            ShowWindow(box, SW_HIDE);
        }
        if (boxVisible || visualVisible) DwmFlush();
        snapshot(true);
    }
    if (!openGesture()) {
        closeMenu();
        return;
    }
    tracking = true;
    SetTimer(window, 1, 15, nullptr);
}
void resolveGesture(unsigned token) {
    int choice = gesture.direction;
    auto mode = session.mode;
    int action = session.action();
    if (!session.finish(token))
        return;
    endTracking();
    const bool useSnapshot = choice >= 0 && mode != Mode::preview &&
        (action == translateArea || action == copyArea);
    if (!useSnapshot)
        releaseFrame();
    if (frozenForGesture) {
        frozenForGesture = false;
        if (!useSnapshot) restoreBox();
    }
    if (choice < 0)
        return;
    if (mode == Mode::preview) {
        wstring name = action == captureMenu  ? L"Alan seçimi"
                       : action == fullScreen ? L"Tam ekran"
                                              : keyCaption(choice);
        SetWindowTextW(feedback, (name + L" seçildi").c_str());
        return;
    }
    if (!frame && (action <= fullScreen || action == copyArea || action == recordScreen))
        DwmFlush();
    run(choice, action);
}
void showSettings() {
    closeMenu();
    refreshRecordingMonitors();
    ShowWindow(window, SW_RESTORE);
    SetForegroundWindow(window);
}
