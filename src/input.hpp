constexpr UINT reopenMessage = WM_APP + 9;
bool frozenForGesture;
constexpr UINT_PTR tapTimer = 6;
HWND tapOwner;
void discardTap() {
    if (!taps.pending) return;
    KillTimer(window, tapTimer);
    taps.pending = false;
    releaseFrame();
}
void endTracking() {
    hudDeferred = false;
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
    discardTap();
    if (session.mode == Mode::idle)
        return;
    session.mode = Mode::idle;
    endTracking();
    hideFrozenView();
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
void beginTracking(unsigned time) {
    if (tracking || overlay || !IsWindowEnabled(window))
        return;
    bool testing = session.mode == Mode::preview;
    if (testing || tapOwner != GetForegroundWindow()) discardTap();
    const bool cached = taps.pending;
    taps.down(time);
    KillTimer(window, tapTimer);
    if (cached && !taps.second) releaseFrame();
    closeMenu();
    if (!GetCursorPos(&origin)) {
        releaseFrame();
        return;
    }
    tapOwner = GetForegroundWindow();
    beginMenu(testing ? Mode::preview : Mode::hold);
    receivedRelativeMotion = false;
    motionX = motionY = 0;
    RAWINPUTDEVICE devices[] = {{1, 2, RIDEV_INPUTSINK, window}, {1, 6, RIDEV_INPUTSINK, window}};
    rawMotion = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    if (!testing) {
        // Freeze hover tooltips before pointer movement and before the gesture HUD is visible.
        selecting = true;
        frozenForGesture = true;
        const bool boxVisible = box && IsWindowVisible(box);
        const bool visualVisible = hideVisualTranslation();
        if (boxVisible) {
            ShowWindow(box, SW_HIDE);
        }
        if (!frame && (boxVisible || visualVisible)) DwmFlush();
        if (!frame) snapshot(true);
        showFrozenView();
    }
    hudDeferred = !testing;
    if (testing && !openGesture()) {
        closeMenu();
        return;
    }
    tracking = true;
    if (!SetTimer(window, 1, 15, nullptr)) closeMenu();
}
void pollHold() {
    updateGesture();
    if (!tracking || !hudDeferred) return;
    unsigned elapsed = GetTickCount() - taps.pressed;
    if (taps.second ? elapsed <= TriggerTaps::tapLimit : elapsed < 105 && !taps.moved) return;
    taps.second = false;
    hudDeferred = false;
    if (!openGesture()) closeMenu();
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
    if (!useSnapshot) hideFrozenView();
    if (!useSnapshot && !taps.pending)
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
    hideFrozenView();
}
void releaseTrigger(unsigned time) {
    updateGesture();
    if (!tracking) return;
    if (session.mode == Mode::hold) {
        if (taps.second && time - taps.pressed <= TriggerTaps::tapLimit) {
            session.finish(session.generation);
            endTracking();
            frozenForGesture = false;
            beginSelection(translateArea);
            hideFrozenView();
            return;
        }
        taps.up(time);
        if (taps.pending && !SetTimer(window, tapTimer, TriggerTaps::interval, nullptr))
            taps.pending = false;
    }
    resolveGesture(session.generation);
}
void showSettings() {
    closeMenu();
    refreshRecordingMonitors();
    ShowWindow(window, SW_RESTORE);
    SetForegroundWindow(window);
}
