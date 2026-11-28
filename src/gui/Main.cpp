#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>

#include "BackupManager.h"
#include "src/application/Config.h"
#include "src/application/Logger.h"
#include "src/integrity/IntegrityManager.h"
#include "src/metadata/HistoryManager.h"
#include "src/recovery/RecoveryManager.h"
#include "src/scheduling/SchedulingManager.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace
{
    constexpr wchar_t WindowClass[] = L"SystemBackupRecoveryWindow";
    constexpr UINT WM_PROGRESS = WM_APP + 1;
    constexpr UINT WM_FINISHED = WM_APP + 2;
    enum : int { SourceEdit = 101, DestEdit, SourceBrowse, DestBrowse, WorkersEdit,
        PolicyCombo, FullButton, IncrementalButton, RestoreButton, VerifyButton, SaveButton,
        RefreshButton, HistoryList, ProgressBar, StatusText };

    HWND mainWindow{}, sourceEdit{}, destEdit{}, workersEdit{}, policyCombo{}, historyList{}, progressBar{}, statusText{};
    std::thread operationThread;
    bool busy = false;
    Application::Config config;

    struct OperationResult { bool success{}; std::wstring message; };

    std::wstring readText(HWND control)
    {
        const auto length = GetWindowTextLengthW(control);
        std::wstring value(static_cast<std::size_t>(length) + 1, L'\0');
        if (length) GetWindowTextW(control, value.data(), length + 1);
        value.resize(static_cast<std::size_t>(length));
        return value;
    }

    std::wstring fromLocalText(const std::string& value)
    {
        if (value.empty()) return {};
        UINT codePage = CP_UTF8;
        DWORD flags = MB_ERR_INVALID_CHARS;
        int size = MultiByteToWideChar(codePage, flags, value.c_str(), -1, nullptr, 0);
        if (size <= 0)
        {
            codePage = CP_ACP;
            flags = 0;
            size = MultiByteToWideChar(codePage, flags, value.c_str(), -1, nullptr, 0);
        }
        if (size <= 0) return std::wstring(value.begin(), value.end());
        std::wstring result(static_cast<std::size_t>(size), L'\0');
        MultiByteToWideChar(codePage, flags, value.c_str(), -1, result.data(), size);
        result.pop_back();
        return result;
    }

    std::string pathToUtf8(const std::filesystem::path& path)
    {
        const auto encoded = path.u8string();
        if (encoded.empty()) return {};
        return {reinterpret_cast<const char*>(encoded.data()), encoded.size()};
    }

    HWND control(DWORD style, const wchar_t* cls, const wchar_t* label, int id,
        HWND parent, DWORD exStyle = 0)
    {
        return CreateWindowExW(exStyle, cls, label, WS_CHILD | WS_VISIBLE | style,
            0, 0, 10, 10, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandleW(nullptr), nullptr);
    }

    HWND label(HWND parent, const wchar_t* text, int id = 0)
    {
        return control(SS_LEFT, L"STATIC", text, id, parent);
    }

    void setControlFont(HWND hwnd)
    {
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    }

    void layout(int width, int height)
    {
        const int margin = 22, labelWidth = 90, buttonWidth = 100, rowHeight = 30;
        auto move = [](HWND hwnd, int x, int y, int w, int h)
        { if (hwnd) MoveWindow(hwnd, x, y, w, h, TRUE); };
        // Child controls are addressed by their IDs so the window remains resizable.
        move(GetDlgItem(mainWindow, 1), margin, 18, width - 2 * margin, 32);
        move(GetDlgItem(mainWindow, 2), margin, 60, labelWidth, rowHeight);
        move(sourceEdit, margin + labelWidth, 60, width - 2 * margin - labelWidth - buttonWidth - 10, rowHeight);
        move(GetDlgItem(mainWindow, SourceBrowse), width - margin - buttonWidth, 60, buttonWidth, rowHeight);
        move(GetDlgItem(mainWindow, 3), margin, 100, labelWidth, rowHeight);
        move(destEdit, margin + labelWidth, 100, width - 2 * margin - labelWidth - buttonWidth - 10, rowHeight);
        move(GetDlgItem(mainWindow, DestBrowse), width - margin - buttonWidth, 100, buttonWidth, rowHeight);
        move(GetDlgItem(mainWindow, 4), margin, 142, labelWidth, rowHeight);
        move(workersEdit, margin + labelWidth, 142, 65, rowHeight);
        move(GetDlgItem(mainWindow, 6), margin + labelWidth + 155, 142, 75, rowHeight);
        move(policyCombo, margin + labelWidth + 230, 140, 115, 180);
        move(GetDlgItem(mainWindow, SaveButton), margin + labelWidth + 355, 142, 125, rowHeight);
        const int gap = 10, actionWidth = std::max(120, (width - 2 * margin - 3 * gap) / 4);
        const int actionY = 188;
        move(GetDlgItem(mainWindow, FullButton), margin, actionY, actionWidth, 36);
        move(GetDlgItem(mainWindow, IncrementalButton), margin + actionWidth + gap, actionY, actionWidth, 36);
        move(GetDlgItem(mainWindow, RestoreButton), margin + 2 * (actionWidth + gap), actionY, actionWidth, 36);
        move(GetDlgItem(mainWindow, VerifyButton), margin + 3 * (actionWidth + gap), actionY, actionWidth, 36);
        move(GetDlgItem(mainWindow, 7), margin, 232, width - 2 * margin, 22);
        move(GetDlgItem(mainWindow, 5), margin, 262, width - 2 * margin - 110, 24);
        move(GetDlgItem(mainWindow, RefreshButton), width - margin - 105, 258, 105, 28);
        move(historyList, margin, 290, width - 2 * margin, std::max(80, height - 372));
        move(progressBar, margin, height - 70, width - 2 * margin, 18);
        move(statusText, margin, height - 44, width - 2 * margin, 24);
    }

    void enableActions(bool enabled)
    {
        busy = !enabled;
        for (const int id : {FullButton, IncrementalButton, RestoreButton, VerifyButton,
            SaveButton, SourceBrowse, DestBrowse, WorkersEdit, PolicyCombo, SourceEdit, DestEdit})
            EnableWindow(GetDlgItem(mainWindow, id), enabled);
        SendMessageW(progressBar, PBM_SETMARQUEE, enabled ? FALSE : TRUE, 25);
        SendMessageW(progressBar, PBM_SETPOS, 0, 0);
    }

    void refreshHistory()
    {
        SendMessageW(historyList, LB_RESETCONTENT, 0, 0);
        try
        {
            const auto records = History::ReadHistory(config.historyFile);
            std::size_t shown = 0;
            for (auto it = records.rbegin(); it != records.rend() && shown < 500; ++it, ++shown)
            {
                const auto line = fromLocalText((it->timestamp.empty() ? std::string{} : it->timestamp + " | ") +
                    it->operation + " | " + it->source + " -> " +
                    it->destination + " | " + it->status);
                SendMessageW(historyList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
            }
        }
        catch (const std::exception& error)
        {
            SetWindowTextW(statusText, (L"History unavailable: " + fromLocalText(error.what())).c_str());
        }
    }

    void chooseFolder(HWND edit, const wchar_t* title)
    {
        BROWSEINFOW browse{};
        browse.hwndOwner = mainWindow;
        browse.lpszTitle = title;
        browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE selected = SHBrowseForFolderW(&browse);
        if (!selected) return;
        wchar_t path[MAX_PATH]{};
        if (SHGetPathFromIDListW(selected, path)) SetWindowTextW(edit, path);
        CoTaskMemFree(selected);
    }

    void startOperation(const wchar_t* operation)
    {
        if (busy) return;
        const auto sourceText = readText(sourceEdit);
        const auto destText = readText(destEdit);
        if (sourceText.empty() || destText.empty())
        {
            MessageBoxW(mainWindow, L"Choose both the source and destination folders first.",
                L"Folders required", MB_OK | MB_ICONWARNING);
            return;
        }
        const std::filesystem::path source(sourceText), destination(destText);
        const auto policy = SendMessageW(policyCombo, CB_GETCURSEL, 0, 0) == 0
            ? Scheduling::Policy::FCFS : Scheduling::Policy::Priority;
        unsigned int workers = config.workerCount;
        try
        {
            const auto value = readText(workersEdit);
            if (!value.empty())
            {
                std::size_t used = 0;
                const auto parsed = std::stoul(value, &used);
                if (used != value.size()) throw std::invalid_argument("Worker count must be numeric.");
                workers = static_cast<unsigned int>(parsed);
            }
        }
        catch (...) { MessageBoxW(mainWindow, L"Worker count must be a number from 1 to 256.", L"Invalid setting", MB_OK | MB_ICONWARNING); return; }
        if (workers < 1 || workers > 256)
        {
            MessageBoxW(mainWindow, L"Worker count must be between 1 and 256.", L"Invalid setting", MB_OK | MB_ICONWARNING);
            return;
        }

        enableActions(false);
        SetWindowTextW(statusText, L"Working... the interface remains responsive.");
        try { operationThread = std::thread([source, destination, workers, policy, operation]
        {
            auto result = std::make_unique<OperationResult>();
            try
            {
                const std::wstring action(operation);
                if (action == L"Full backup" || action == L"Incremental backup")
                {
                    const bool incremental = action == L"Incremental backup";
                    std::string detail;
                    result->success = Backup::BackupManager::createBackupConcurrent(source,
                        destination, incremental, workers, policy,
                        [](std::size_t done, std::size_t total)
                        { PostMessageW(mainWindow, WM_PROGRESS, done, total); }, &detail);
                    result->message = result->success ? action + L" completed." :
                        action + L" failed: " + fromLocalText(detail);
                    try { History::RecordHistory({incremental ? "incremental" : "full", pathToUtf8(source),
                        pathToUtf8(destination), result->success ? "Success" : "Failed"}, config.historyFile); }
                    catch (const std::exception& error)
                    { result->message += L" History write failed: " + fromLocalText(error.what()); }
                }
                else if (action == L"Restore")
                {
                    // The GUI keeps Source as the restore target and Destination as the backup folder.
                    result->success = Recovery::restoreBackup(destination, source);
                    result->message = result->success ? L"Restore completed." : L"Restore failed. Review source and destination.";
                    try { History::RecordHistory({"restore", pathToUtf8(destination), pathToUtf8(source),
                        result->success ? "Success" : "Failed"}, config.historyFile); }
                    catch (const std::exception& error)
                    { result->message += L" History write failed: " + fromLocalText(error.what()); }
                }
                else
                {
                    const auto report = Integrity::IntegrityManager::verify(source, destination);
                    result->success = report.ok();
                    std::size_t matched = 0, mismatched = 0;
                    for (const auto& file : report.files)
                    {
                        if (file.status == Integrity::FileStatus::Match) ++matched;
                        else ++mismatched;
                    }
                    result->message = (result->success ? L"Integrity verified: " : L"Integrity issues found: ") +
                        std::to_wstring(matched) + L" matching, " + std::to_wstring(mismatched) + L" issue(s).";
                    try { History::RecordHistory({"verify", pathToUtf8(source), pathToUtf8(destination),
                        result->success ? "Success" : "Failed"}, config.historyFile); }
                    catch (const std::exception& error)
                    { result->message += L" History write failed: " + fromLocalText(error.what()); }
                }
                const std::string actionName = action == L"Full backup" ? "Full backup" :
                    action == L"Incremental backup" ? "Incremental backup" :
                    action == L"Restore" ? "Restore" : "Verify";
                Application::Logger(config.logFile).info(actionName +
                    (result->success ? " completed" : " failed"));
            }
            catch (const std::exception& error)
            {
                result->success = false;
                result->message = L"Operation failed: " + fromLocalText(error.what());
            }
            PostMessageW(mainWindow, WM_FINISHED, 0, reinterpret_cast<LPARAM>(result.release()));
        }); }
        catch (const std::exception& error)
        {
            enableActions(true);
            SetWindowTextW(statusText, (L"Could not start operation: " + fromLocalText(error.what())).c_str());
        }
    }

    LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_CREATE:
        {
            mainWindow = window;
            config = Application::Config::load();
            label(window, L"SYSTEM BACKUP AND RECOVERY", 1);
            label(window, L"Source folder", 2);
            sourceEdit = control(WS_BORDER | ES_AUTOHSCROLL, L"EDIT", config.defaultSource.wstring().c_str(), SourceEdit, window, WS_EX_CLIENTEDGE);
            control(BS_PUSHBUTTON, L"BUTTON", L"Browse...", SourceBrowse, window);
            label(window, L"Destination", 3);
            destEdit = control(WS_BORDER | ES_AUTOHSCROLL, L"EDIT", config.defaultBackup.wstring().c_str(), DestEdit, window, WS_EX_CLIENTEDGE);
            control(BS_PUSHBUTTON, L"BUTTON", L"Browse...", DestBrowse, window);
            label(window, L"Workers", 4);
            workersEdit = control(WS_BORDER | ES_NUMBER | ES_AUTOHSCROLL, L"EDIT",
                std::to_wstring(config.workerCount).c_str(), WorkersEdit, window, WS_EX_CLIENTEDGE);
            label(window, L"Scheduling", 6);
            policyCombo = control(CBS_DROPDOWNLIST | WS_VSCROLL, L"COMBOBOX", L"", PolicyCombo, window);
            SendMessageW(policyCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"FCFS"));
            SendMessageW(policyCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Priority"));
            SendMessageW(policyCombo, CB_SETCURSEL, config.schedulingPolicy == "fcfs" ? 0 : 1, 0);
            control(BS_PUSHBUTTON, L"BUTTON", L"Save settings", SaveButton, window);
            control(BS_PUSHBUTTON, L"BUTTON", L"Full backup", FullButton, window);
            control(BS_PUSHBUTTON, L"BUTTON", L"Incremental", IncrementalButton, window);
            control(BS_PUSHBUTTON, L"BUTTON", L"Restore", RestoreButton, window);
            control(BS_PUSHBUTTON, L"BUTTON", L"Verify integrity", VerifyButton, window);
            label(window, L"BACKUP HISTORY", 5);
            label(window, L"Restore copies Destination (backup) into Source. Verify compares Source contents to Destination.", 7);
            control(BS_PUSHBUTTON, L"BUTTON", L"Refresh", RefreshButton, window);
            historyList = control(WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
                L"LISTBOX", L"", HistoryList, window, WS_EX_CLIENTEDGE);
            INITCOMMONCONTROLSEX common{sizeof(common), ICC_PROGRESS_CLASS};
            InitCommonControlsEx(&common);
            progressBar = control(PBS_MARQUEE, PROGRESS_CLASSW, L"", ProgressBar, window);
            statusText = label(window, L"Ready");
            for (HWND child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) setControlFont(child);
            SetWindowTextW(statusText, L"Ready");
            refreshHistory();
            return 0;
        }
        case WM_SIZE: layout(LOWORD(lParam), HIWORD(lParam)); return 0;
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {760, 560};
            return 0;
        case WM_COMMAND:
            switch (LOWORD(wParam))
            {
            case SourceBrowse: chooseFolder(sourceEdit, L"Choose the source folder"); return 0;
            case DestBrowse: chooseFolder(destEdit, L"Choose the destination folder"); return 0;
            case FullButton: startOperation(L"Full backup"); return 0;
            case IncrementalButton: startOperation(L"Incremental backup"); return 0;
            case RestoreButton: startOperation(L"Restore"); return 0;
            case VerifyButton: startOperation(L"Verify"); return 0;
            case RefreshButton: refreshHistory(); return 0;
            case SaveButton:
                try
                {
                    config.defaultSource = readText(sourceEdit);
                    config.defaultBackup = readText(destEdit);
                    const auto countText = readText(workersEdit);
                    std::size_t used = 0;
                    const auto count = std::stoul(countText, &used);
                    if (used != countText.size()) throw std::invalid_argument("Worker count must be numeric.");
                    if (count < 1 || count > 256) throw std::runtime_error("Worker count must be between 1 and 256.");
                    config.workerCount = static_cast<unsigned int>(count);
                    config.schedulingPolicy = SendMessageW(policyCombo, CB_GETCURSEL, 0, 0) == 0 ? "fcfs" : "priority";
                    config.save();
                    SetWindowTextW(statusText, L"Settings saved for this Windows user.");
                }
                catch (const std::exception& error)
                { MessageBoxW(window, fromLocalText(error.what()).c_str(), L"Could not save settings", MB_OK | MB_ICONERROR); }
                return 0;
            }
            break;
        case WM_PROGRESS:
        {
            const auto total = static_cast<std::size_t>(lParam);
            if (total)
            {
                SendMessageW(progressBar, PBM_SETMARQUEE, FALSE, 0);
                SendMessageW(progressBar, PBM_SETRANGE32, 0, static_cast<LPARAM>(total));
                SendMessageW(progressBar, PBM_SETPOS, static_cast<WPARAM>(wParam), 0);
            }
            return 0;
        }
        case WM_FINISHED:
        {
            std::unique_ptr<OperationResult> result(reinterpret_cast<OperationResult*>(lParam));
            if (operationThread.joinable()) operationThread.join();
            enableActions(true);
            SetWindowTextW(statusText, result->message.c_str());
            refreshHistory();
            return 0;
        }
        case WM_CLOSE:
            if (busy)
            {
                MessageBoxW(window, L"Wait for the current operation to finish before closing.", L"Operation in progress", MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            DestroyWindow(window); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    INITCOMMONCONTROLSEX common{sizeof(common), ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&common);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = WindowClass;
    if (!RegisterClassExW(&wc)) return 1;
    HWND window = CreateWindowExW(0, WindowClass, L"System Backup & Recovery",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 900, 620,
        nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, show);
    UpdateWindow(window);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
