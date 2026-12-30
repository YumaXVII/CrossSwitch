#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shlobj.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <commdlg.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <memory>
#include "gesture_choice.hpp"
#include <vector>
#include <thread>
#include <atomic>
#include <cstdint>
#include <deque>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <chrono>
#include <mfapi.h>
#include <codecapi.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include "embedded_translation.hpp"
#include "poe_translation.hpp"
#include "capture_pixels.hpp"
using std::wstring;

namespace {
constexpr wchar_t title[] = L"CrossSwitch";
wstring recordingMonitor;
enum class RecordSource { monitor, area, window };
RecordSource recordSource = RecordSource::monitor;
constexpr int recordingFrameRates[] = {15, 30, 60};
int recordingFps = 15;
bool preferRecordingGpu = true;
bool recordSystemAudio = false, recordMicrophone = false;
constexpr wchar_t regPath[] = L"Software\\YonKisayol";
constexpr UINT trayMessage = WM_APP + 1;
UINT taskbarCreated;
const wchar_t *directions[] = {L"Sağ", L"Sol", L"Yukarı", L"Aşağı"};
const wchar_t *actions[] = {L"Alanı Türkçeye çevir", L"Ekran görüntüsü", L"Tüm ekranı kaydet",
                            L"Uygulama çalıştır", L"Kapalı", L"Ekrandan metin kopyala", L"Ekran kaydını başlat/durdur"};
const wchar_t *extensions[] = {L"png", L"jpg", L"bmp"};
int mapping[] = {translateArea, captureMenu, copyArea, recordScreen};
wstring apps[4], folder;
UINT trigger = VK_F8;
constexpr UINT triggerButtonId = 10;
constexpr UINT triggerPressedMessage = WM_APP + 10;
constexpr UINT triggerReleasedMessage = WM_APP + 11;
constexpr UINT triggerAssignedMessage = WM_APP + 12;
constexpr UINT triggerChordMessage = WM_APP + 13;
HHOOK keyboardHook, mouseHook;
UINT assigningKey, heldTrigger;
bool waitingForTrigger;
bool mouseTrigger(UINT key) {
    return key == VK_MBUTTON || key == VK_XBUTTON1 || key == VK_XBUTTON2;
}
bool supportedTrigger(UINT key) {
    return mouseTrigger(key) || (key >= VK_BACK && key < 255 && key != VK_PACKET && key != VK_PROCESSKEY);
}
wstring triggerName(UINT key) {
    if (key == VK_MBUTTON) return L"Orta fare";
    if (key == VK_XBUTTON1) return L"Yan düğme 1";
    if (key == VK_XBUTTON2) return L"Yan düğme 2";
    if (key >= VK_F1 && key <= VK_F24)
        return L"F" + std::to_wstring(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
        return L"Num " + std::to_wstring(key - VK_NUMPAD0);
    if (key == VK_LWIN || key == VK_RWIN)
        return key == VK_LWIN ? L"Sol Windows" : L"Sağ Windows";
    const UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    wchar_t name[64]{};
    const LONG parameter = ((scan & 0xff) << 16) | ((scan & 0xff00) ? (1 << 24) : 0);
    if (scan && GetKeyNameTextW(parameter, name, int(std::size(name))))
        return name;
    return L"Tuş " + std::to_wstring(key);
}
int format = 0;
HWND window, overlay, keyBox, folderBox, consentButton;
bool consent, tracking, dragging;
POINT start, end, origin;
long motionX, motionY;
bool rawMotion;
int leftEdge, topEdge, width, height, captureAction;
HDC frame;
HBITMAP pixels;
HGDIOBJ oldBitmap;
HFONT font;

NOTIFYICONDATAW tray{sizeof(tray)};
HINSTANCE instance;
#include "glass_style.hpp"
#include "translation_box.hpp"
#include "visual_translation.hpp"

void error(const wchar_t *msg) {
    MessageBoxW(window, msg, title, MB_OK | MB_ICONWARNING | MB_TOPMOST);
}

#include "preferences.hpp"
#include "internal_process.hpp"
#include "translation_job.hpp"
void cancelTranslation() {
    job.cancel();
    retrySource.clear();
    clearVisualTranslation();
}
using Microsoft::WRL::ComPtr;
#include "recording_capture.hpp"
#include "capture.hpp"
void beginSelection(int action);
void discardTap();
#include "recording.hpp"
wstring sessionApps[4];
void run(int direction, int selectedCapture = -1) {
    int action = selectedCapture == -1 ? mapping[direction] : selectedCapture;
    if (action == disabled || overlay)
        return;
    if (action == launchApp) {
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        auto path = sessionApps[direction];
        auto dir = path.substr(0, path.find_last_of(L'\\'));
        if (path.size() < 5 || _wcsicmp(path.c_str() + path.size() - 4, L".exe") ||
            !CreateProcessW(path.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(),
                            &si, &pi))
            error(L"Uygulama açılamadı. Ayarlardan geçerli bir .exe dosyası seçin.");
        else {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
        return;
    }
    if (action == recordScreen) { toggleRecording(); return; }
    beginSelection(action);
}
void beginSelection(int action) {
    if (overlay) return;
    discardTap();
    returnFocus = GetForegroundWindow();
    selecting = true;
    const bool visualVisible = hideVisualTranslation();
    const bool boxVisible = box && IsWindowVisible(box);
    if (boxVisible) ShowWindow(box, SW_HIDE);
    if (!frame && (visualVisible || boxVisible)) DwmFlush();
    captureAction = action;
    const bool textCapture = action == translateArea || action == copyArea;
    if (!frame && !snapshot(textCapture)) {
        restoreBox();
        error(textCapture ? L"Okunabilir ekran görüntüsü alınamadı. Açıklama görünürken tekrar deneyin."
                          : L"Ekran görüntüsü alınamadı.");
        return;
    }
    if (action == fullScreen) {
        finishCapture({0, 0, width, height});
        restoreBox();
        return;
    }
    if (!prepareSelectorBuffer()) {
        restoreBox();
        releaseFrame();
        error(L"Alan seçme yüzeyi açılamadı.");
        return;
    }
    overlay =
        CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"YonSelect", title, WS_POPUP, leftEdge,
                        topEdge, width, height, nullptr, nullptr, instance, nullptr);
    if (!overlay) {
        releaseSelectorBuffer();
        restoreBox();
        releaseFrame();
        error(L"Alan seçme penceresi açılamadı.");
        return;
    }
    ShowWindow(overlay, SW_SHOW);
    UpdateWindow(overlay);
    SetForegroundWindow(overlay);
    SetFocus(overlay);
}
#include "settings.hpp"
#include "gesture_hud.hpp"

#include "input.hpp"

void promptTrigger(bool waiting) {
    waitingForTrigger = waiting;
    if (keyBox)
        SetWindowTextW(keyBox, waiting ? L"Bir tuşa bas…" : triggerName(trigger).c_str());
}

bool controlKey(UINT key) {
    return key == VK_CONTROL || key == VK_LCONTROL || key == VK_RCONTROL;
}

bool handleTriggerButton(UINT key, bool down) {
    if (key == assigningKey && assigningKey) {
        if (!down) {
            assigningKey = 0;
            if (waitingForTrigger) PostMessageW(window, triggerAssignedMessage, key, 0);
        }
        return true;
    }
    if (key == heldTrigger && heldTrigger) {
        if (!down) {
            heldTrigger = 0;
            PostMessageW(window, triggerReleasedMessage, key, GetTickCount());
        }
        return !controlKey(key);
    }
    if (down && !mouseTrigger(key) && controlKey(heldTrigger))
        PostMessageW(window, triggerChordMessage, heldTrigger, 0);
    if (down && waitingForTrigger && !assigningKey && GetFocus() == keyBox && supportedTrigger(key)) {
        assigningKey = key;
        return true;
    }
    if (down && !overlay && !waitingForTrigger && !heldTrigger && IsWindowEnabled(window) && key == trigger) {
        heldTrigger = key;
        PostMessageW(window, triggerPressedMessage, key, GetTickCount());
        return !controlKey(key);
    }
    return false;
}

LRESULT CALLBACK triggerKeyboardProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        const UINT key = reinterpret_cast<const KBDLLHOOKSTRUCT*>(l)->vkCode;
        if (handleTriggerButton(key, w == WM_KEYDOWN || w == WM_SYSKEYDOWN)) return 1;
    }
    return CallNextHookEx(keyboardHook, code, w, l);
}

LRESULT CALLBACK triggerMouseProc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        if (w == WM_MBUTTONDOWN || w == WM_MBUTTONUP) {
            if (handleTriggerButton(VK_MBUTTON, w == WM_MBUTTONDOWN)) return 1;
        } else if (w == WM_XBUTTONDOWN || w == WM_XBUTTONUP) {
            const auto button = HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(l)->mouseData);
            if (button == XBUTTON1 || button == XBUTTON2) {
                if (handleTriggerButton(button == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2,
                                        w == WM_XBUTTONDOWN)) return 1;
            }
        }
    }
    return CallNextHookEx(mouseHook, code, w, l);
}
void finishRecording(RecordingResult result, const wstring& recoveryPath) {
    hideRecordingBadge();
    refreshAssignment();
    if (session.mode != Mode::idle) renderGesture(hudPosition);
    const bool moved = recoveryPath.empty();
    recordingStatus(title, result == RecordingResult::saved && moved ?
                           L"Ekran kaydı klasöre kaydedildi." : nullptr);
    if (recordingPlayable(result)) {
        wstring message;
        if (result == RecordingResult::systemInterrupted)
            message = L"Sistem sesi kesildi. O ana kadarki kayıt tamamlandı.";
        if (result == RecordingResult::windowInterrupted)
            message = L"Seçili pencere kapandı, küçültüldü veya boyutu değişti. O ana kadarki kayıt tamamlandı.";
        if (result == RecordingResult::microphoneInterrupted)
            message = L"Mikrofon bağlantısı kesildi. O ana kadarki kayıt tamamlandı.";
        if (!moved) {
            if (!message.empty()) message += L"\n\n";
            message += L"Kayıt son adına taşınamadı. Oynatılabilir dosya burada korundu:\n" +
                       recoveryPath;
        }
        if (!message.empty()) error(message.c_str());
    } else if (result == RecordingResult::systemUnavailable)
        error(L"Sistem sesi açılamadı. Windows ses çıkış aygıtını kontrol edin veya Sistem sesi seçimini kapatın.");
    else if (result == RecordingResult::microphoneUnavailable)
        error(L"Mikrofon açılamadı. Windows mikrofon aygıtını ve izinlerini kontrol edin veya Mikrofon seçimini kapatın.");
    else if (result == RecordingResult::windowUnavailable)
        error(L"Seçili pencerenin görüntüsü alınamadı. Alan veya monitör kaydını deneyin.");
    else if (result != RecordingResult::cancelled) {
        wstring message = L"Ekran kaydı tamamlanamadı. Klasörü ve Windows medya bileşenlerini kontrol edin.";
        if (!recoveryPath.empty())
            message += L"\n\nGeçici dosya burada kaldı ve oynatılamayabilir:\n" + recoveryPath;
        error(message.c_str());
    }
}

void pollRecording() {
    if (!recordingJob.active()) return;
    RecordingChannel& channel = *recordingJob.channel;
    if (WaitForSingleObject(recordingJob.process, 0) == WAIT_OBJECT_0) {
        const auto result = static_cast<RecordingResult>(readRecordingFlag(channel.result));
        wstring recoveryPath;
        if (readRecordingFlag(channel.retained) || result == RecordingResult::failed) {
            const wstring temporary = wstring(channel.path) + L".part.mp4";
            if (GetFileAttributesW(temporary.c_str()) != INVALID_FILE_ATTRIBUTES)
                recoveryPath = temporary;
        }
        if (recordingPlayable(result)) lastRecordingSize = recordingOutputSize(channel.source);
        recordingJob.close();
        refreshCaptureResolutions();
        finishRecording(result, recoveryPath);
        return;
    }
    const LONG backend = readRecordingFlag(channel.backend);
    if (backend < 0 || recordingJob.stopping()) return;
    if (!badgeBegan) {
        showRecordingBadge(backend);
        refreshAssignment();
        if (session.mode != Mode::idle) renderGesture(hudPosition);
        const wchar_t* encoder = (backend & 2) ? L"GPU ile kodlanıyor." : L"CPU ile kodlanıyor.";
        recordingStatus(L"CrossSwitch · Ekran kaydı sürüyor", encoder);
    } else if (badgeBackend != WPARAM(backend)) {
        badgeBackend = backend;
        updateRecordingBadge();
    }
}
LRESULT CALLBACK settingsProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == taskbarCreated && tray.hWnd) {
        Shell_NotifyIconW(NIM_ADD, &tray);
        return 0;
    }
    switch (m) {
    case triggerPressedMessage:
        if (w == trigger && !waitingForTrigger)
            beginTracking(unsigned(l));
        return 0;
    case triggerReleasedMessage:
        if (tracking && w == trigger) {
            releaseTrigger(unsigned(l));
        }
        return 0;
    case triggerChordMessage:
        if (tracking && w == trigger) closeMenu();
        return 0;
    case triggerAssignedMessage:
        if (waitingForTrigger) {
            closeMenu();
            if (save(L"trigger", std::to_wstring(w))) trigger = UINT(w);
            promptTrigger(false);
        }
        return 0;
    case reopenMessage:
        openClickMenu();
        return 0;
    case savedMessage:
        if (saving)
            --saving;
        if (w && l) {
            lastScreenshotSize = {LONG(w), LONG(l)};
            refreshCaptureResolutions();
        }
        if (!w && MessageBoxW(window, L"Görüntü yazılamadı. Başka bir klasör seçmek ister misin?",
                              title, MB_YESNO | MB_TOPMOST) == IDYES)
            chooseFolder();
        return 0;
    case screenshotClipboardMessage: {
        NOTIFYICONDATAW notification{sizeof(notification)};
        notification.hWnd = h;
        notification.uID = tray.uID;
        notification.uFlags = NIF_INFO;
        notification.dwInfoFlags = NIIF_WARNING;
        wcscpy_s(notification.szInfoTitle, title);
        wcscpy_s(notification.szInfo, L"Ekran alıntısı panoya kopyalanamadı.");
        Shell_NotifyIconW(NIM_MODIFY, &notification);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        if (overlay) SendMessageW(overlay, WM_CLOSE, 0, 0);
        closeMenu();
        if (recordingJob.active() && !recordingJob.stopping()) toggleRecording();
        refreshRecordingMonitors();
        return 0;
    case WM_DPICHANGED: {
        if (!keyBox)
            break;
        promptTrigger(false);
        RECT pos = *reinterpret_cast<RECT *>(l);
        SetWindowPos(h, nullptr, pos.left, pos.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        while (auto child = GetWindow(h, GW_CHILD))
            DestroyWindow(child);
        keyBox = nullptr;
        screenshotResolution = recordingResolution = nullptr;
        DeleteObject(font);
        DeleteObject(sectionFont);
        DeleteObject(headingFont);
        DeleteObject(cardFont);
        buildSettings();
        return 0;
    }
    case WM_DRAWITEM: {
        auto item = reinterpret_cast<DRAWITEMSTRUCT *>(l);
        if (item && item->CtlType == ODT_BUTTON &&
            (item->CtlID == exeId || item->CtlID == 20 || item->CtlID == 23 || item->CtlID == 24 ||
             item->CtlID == guideButtonId || item->CtlID == triggerButtonId)) {
            drawSettingsButton(*item);
            return TRUE;
        }
        if (item && item->CtlID >= keyBase && item->CtlID < keyBase + 4) {
            drawDirection(*item);
            return TRUE;
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(h, &paint);
        paintSettingsCanvas(dc);
        EndPaint(h, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLORSTATIC:
        if (reinterpret_cast<HWND>(l) == screenshotResolution || reinterpret_cast<HWND>(l) == recordingResolution) {
            SetBkMode((HDC)w, OPAQUE);
            SetBkColor((HDC)w, panelBackground);
            SetTextColor((HDC)w, mutedText);
            return reinterpret_cast<LRESULT>(panelBrush());
        }
        if (reinterpret_cast<HWND>(l) == assignmentHint || reinterpret_cast<HWND>(l) == assignmentTitle) {
            SetBkMode((HDC)w, OPAQUE);
            SetBkColor((HDC)w, panelBackground);
            SetTextColor((HDC)w, reinterpret_cast<HWND>(l) == assignmentHint ? mutedText : settingsText);
            return reinterpret_cast<LRESULT>(panelBrush());
        }
        if (reinterpret_cast<HWND>(l) != folderBox) {
            SetBkMode((HDC)w, TRANSPARENT);
            SetTextColor((HDC)w, settingsText);
            return reinterpret_cast<LRESULT>(GetStockObject(NULL_BRUSH));
        }
        [[fallthrough]];
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        SetTextColor((HDC)w, settingsText);
        SetBkColor((HDC)w, fieldBackground);
        return (LRESULT)fieldBrush();
    case WM_CTLCOLORBTN:
        SetTextColor((HDC)w, settingsText);
        SetBkColor((HDC)w, panelBackground);
        return (LRESULT)panelBrush();
        case WM_COMMAND: {
        int id = LOWORD(w), event = HIWORD(w);
        if (id >= keyBase && id < keyBase + 4 && event == BN_CLICKED) {
            selectedDirection = id - keyBase;
            refreshAssignment();
        } else if (id == actionId && event == CBN_SELCHANGE) {
            int i = selectedDirection;
            int choice = int(SendMessageW(assignmentBox, CB_GETCURSEL, 0, 0));
            if (choice >= 0 && choice <= recordScreen && (choice != 3 || !apps[i].empty() || pickApp(i))) {
                if (save(setting(L"action", i), std::to_wstring(choice)))
                    mapping[i] = choice;
            }
            refreshAssignment();
        } else if (id == exeId && event == BN_CLICKED) {
            if (pickApp(selectedDirection))
                refreshAssignment();
        } else if (id == triggerButtonId && (event == BN_CLICKED || event == BN_DOUBLECLICKED)) {
            closeMenu();
            SetFocus(keyBox);
            promptTrigger(!waitingForTrigger);
        } else if (id == triggerButtonId && event == BN_KILLFOCUS) {
            promptTrigger(false);
        } else if (id == 20)
            chooseFolder();
        else if (id == 21 && event == CBN_SELCHANGE) {
            int next = int(SendMessageW((HWND)l, CB_GETCURSEL, 0, 0));
            if (save(L"format", std::to_wstring(next)))
                format = next;
            else
                SendMessageW((HWND)l, CB_SETCURSEL, format, 0);
        } else if ((id == systemAudioId || id == microphoneId) && event == BN_CLICKED) {
            bool& enabled = id == systemAudioId ? recordSystemAudio : recordMicrophone;
            HWND control = reinterpret_cast<HWND>(l);
            const bool next = SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (save(id == systemAudioId ? L"recordSystemAudio" : L"recordMicrophone", next ? L"1" : L"0"))
                enabled = next;
            else
                SendMessageW(control, BM_SETCHECK, enabled ? BST_CHECKED : BST_UNCHECKED, 0);
        } else if (id == gpuEncodingId && event == BN_CLICKED) {
            HWND checkbox = reinterpret_cast<HWND>(l);
            const bool next = SendMessageW(checkbox, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (save(L"preferRecordingGpu", next ? L"1" : L"0"))
                preferRecordingGpu = next;
            else
                SendMessageW(checkbox, BM_SETCHECK, preferRecordingGpu ? BST_CHECKED : BST_UNCHECKED, 0);
        } else if (id == recordingFpsId && event == CBN_SELCHANGE) {
            HWND combo = reinterpret_cast<HWND>(l);
            const int choice = int(SendMessageW(combo, CB_GETCURSEL, 0, 0));
            if (choice >= 0 && choice < 3 &&
                save(L"recordingFps", std::to_wstring(recordingFrameRates[choice])))
                recordingFps = recordingFrameRates[choice];
            else
                SendMessageW(combo, CB_SETCURSEL, recordingFps == 60 ? 2 : recordingFps == 30 ? 1 : 0, 0);
        } else if (id == recordSourceId && event == CBN_SELCHANGE) {
            const int choice = int(SendMessageW(recordSourceBox, CB_GETCURSEL, 0, 0));
            if (choice >= 0 && choice <= 2 && save(L"recordSource", std::to_wstring(choice)))
                recordSource = static_cast<RecordSource>(choice);
            SendMessageW(recordSourceBox, CB_SETCURSEL, int(recordSource), 0);
            EnableWindow(monitorBox, recordSource == RecordSource::monitor);
            refreshCaptureResolutions();
        } else if (id == monitorId && event == CBN_SELCHANGE) {
            int choice = int(SendMessageW(monitorBox, CB_GETCURSEL, 0, 0));
            if (choice >= 0 && choice < int(monitorChoices.size()) &&
                save(L"recordingMonitor", monitorChoices[choice]))
                recordingMonitor = monitorChoices[choice];
            else
                refreshRecordingMonitors();
            refreshCaptureResolutions();
        } else if (id == 22) {
            bool next = SendMessageW(consentButton, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (save(L"shareText", next ? L"1" : L"0"))
                consent = next;
            else
                SendMessageW(consentButton, BM_SETCHECK, consent ? BST_CHECKED : BST_UNCHECKED, 0);
            if (!consent) {
                cancelOnlineTranslation();
                if (box)
                    SendMessageW(box, WM_CLOSE, 0, 0);
            }
        } else if (id == 24) {
            SetWindowTextW(feedback, L"");
            openClickMenu(Mode::preview);
        } else if (id == guideButtonId && event == BN_CLICKED) {
            const auto opened = ShellExecuteW(h, L"open",
                L"https://github.com/YumaXVII/CrossSwitch/blob/main/docs/KULLANIM.md",
                nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(opened) <= 32)
                error(L"Kullanım kılavuzu tarayıcıda açılamadı.");
        } else if (id == 23)
            ShowWindow(h, SW_HIDE);
        return 0;
    }
    case WM_INPUT: {
        RAWINPUT input{};
        UINT size = sizeof(input);
        if (!tracking || GetRawInputData((HRAWINPUT)l, RID_INPUT, &input, &size,
                                         sizeof(RAWINPUTHEADER)) == UINT(-1))
            break;
        if (input.header.dwType == RIM_TYPEKEYBOARD) {
            const auto &key = input.data.keyboard;
            if (key.VKey == VK_ESCAPE && trigger != VK_ESCAPE && !(key.Flags & RI_KEY_BREAK)) {
                closeMenu();
                break;
            }
        } else if (input.header.dwType == RIM_TYPEMOUSE) {
            const auto &mouse = input.data.mouse;
            if (!(mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                if (mouse.lLastX || mouse.lLastY)
                    receivedRelativeMotion = true;
                motionX += mouse.lLastX;
                motionY += mouse.lLastY;
            }
            updateGesture();
            if (tracking && !hudDeferred && gesture.capture != -1 && (mouse.usButtonFlags & RI_MOUSE_WHEEL)) {
                gesture.capture = short(mouse.usButtonData) > 0 ? fullScreen : captureMenu;
                gesture.pivot = motionY;
                renderGesture(hudPosition);
            }
        }
        break;
    }
    case WM_TIMER:
        if (w == recordingPollTimer)
            pollRecording();
        if (w == recordingTimer)
            updateRecordingBadge();
        if (w == 3 && !saving) {
            DestroyWindow(h);
            return 0;
        }
        if (w == 2)
            pollTranslation();
        if (w == 1 && tracking) pollHold();
        if (w == tapTimer && taps.pending && GetTickCount() - taps.released >= TriggerTaps::interval)
            discardTap();
        return 0;
    case trayMessage:
        if (l == WM_LBUTTONUP)
            openClickMenu();
        if (l == WM_RBUTTONUP) {
            closeMenu();
            POINT p;
            GetCursorPos(&p);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, L"Ayarlar");
            AppendMenuW(menu, MF_STRING, 3, recordingJob.active() ?
                        L"Ekran kaydını durdur" : L"Ekran kaydını başlat");
            AppendMenuW(menu, MF_STRING, 2, L"Çıkış");
            SetForegroundWindow(h);
            int cmd =
                TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, nullptr);
            DestroyMenu(menu);
            if (cmd == 1)
                showSettings();
            if (cmd == 3) { DwmFlush(); toggleRecording(); }
            if (cmd == 2) {
                if (saving)
                    SetTimer(h, 3, 100, nullptr);
                else
                    DestroyWindow(h);
            }
        }
        return 0;
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_DESTROY:
        hideRecordingBadge();
        recordingJob.stopAndClose();
        closeMenu();
        if (keyboardHook) UnhookWindowsHookEx(keyboardHook);
        if (mouseHook) UnhookWindowsHookEx(mouseHook);
        Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
} // namespace
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int) {
    if (args && wcsncmp(args, L"--translate ", 12) == 0) return runEmbeddedTranslation(args + 12);
    if (args && wcsncmp(args, L"--record ", 9) == 0) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        return runRecordingWorker(args + 9);
    }
    instance = inst;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\YonKisayol-326acbb6");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"YonSettings", nullptr);
        if (other) {
            PostMessageW(other, reopenMessage, 0, 0);
        }
        return 0;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput gd;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &gd, nullptr) != Gdiplus::Ok)
        return 1;
    loadSettings();
    WNDCLASSW wc{};
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(101));
    wc.hbrBackground = settingsBrush();
    wc.lpfnWndProc = settingsProc;
    wc.lpszClassName = L"YonSettings";
    RegisterClassW(&wc);
    wc.lpfnWndProc = selectProc;
    wc.lpszClassName = L"YonSelect";
    wc.hCursor = LoadCursor(nullptr, IDC_CROSS);
    wc.hbrBackground = nullptr;
    RegisterClassW(&wc);
    window = CreateWindowW(L"YonSettings", title,
                           WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
                           CW_USEDEFAULT, 582, 500, nullptr, nullptr, inst, nullptr);
    if (!window)
        return 1;
    buildSettings();
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(101));
    tray.uCallbackMessage = trayMessage;
    wcscpy_s(tray.szTip, title);
    Shell_NotifyIconW(NIM_ADD, &tray);
    openClickMenu();
    keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, triggerKeyboardProc, instance, 0);
    mouseHook = SetWindowsHookExW(WH_MOUSE_LL, triggerMouseProc, instance, 0);
    if (!keyboardHook || !mouseHook)
        error(L"Klavye veya fare tetikleyicisi başlatılamadı. CrossSwitch’i yeniden açmayı dene.");
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        int controlId = GetDlgCtrlID(msg.hwnd);
        if (msg.message == WM_KEYDOWN && controlId >= keyBase && controlId < keyBase + 4 &&
            GetParent(msg.hwnd) == window) {
            auto k = msg.wParam;
            if (k == VK_RETURN) {
                SetFocus(assignmentBox);
                SendMessageW(assignmentBox, CB_SHOWDROPDOWN, TRUE, 0);
                continue;
            }
            if (k >= VK_LEFT && k <= VK_DOWN) {
                selectedDirection = k == VK_RIGHT ? 0 : k == VK_LEFT ? 1 : k == VK_UP ? 2 : 3;
                SetFocus(directionKeys[selectedDirection]);
                refreshAssignment();
                continue;
            }
        }
        if (msg.hwnd == gestureHud || !IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (gestureHud)
        DestroyWindow(gestureHud);
    cancelTranslation();
    if (box)
        DestroyWindow(box);
    if (visualTranslation)
        DestroyWindow(visualTranslation);
    DeleteObject(boxBrush);
    DeleteObject(boxFont);
    DeleteObject(boxTitleFont);
    DeleteObject(boxButtonFont);
    DeleteObject(headingFont);
    DeleteObject(cardFont);
    DeleteObject(sectionFont);
    for (auto icon : appIcons)
        if (icon)
            DestroyIcon(icon);
    DeleteObject(font);
    releaseFrame();
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    CloseHandle(lock);
    return 0;
}
