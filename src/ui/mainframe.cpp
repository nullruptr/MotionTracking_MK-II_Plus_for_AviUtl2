#include "mainframe.hpp"
#include "constants.hpp"
#include "ownerdraw.hpp"
#include "progress_dlg/progress_dlg.hpp"
#include "numeric_data/numeric_data.hpp"
#include "pre_track/pre_track.hpp"
#include "edit_result/edit_result.hpp"
#include "aviutl2_sdk/plugin2.h"
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winuser.h>

LOG_HANDLE* logger = nullptr;
CONFIG_HANDLE* config = nullptr;

// 画像をとってくるときに使う変数で、向こうではexternで配置されているはず
bool getImageFromAUX = false;
bool finishedFilter = false;
std::mutex mtx;
std::condition_variable cov;
cv::Mat ocvImage;
// --

// Analyze
std::vector<bool> track_found;
std::vector<cv::Rect2d> track_result;



const wchar_t* sg_strength_options[] = { L"Weak", L"Medium", L"Strong", L"Custom" };
const int SG_STRENGTH_N = sizeof(sg_strength_options) / sizeof(sg_strength_options[0]);
const int SG_STRENGTH_DETAIL_INDEX = SG_STRENGTH_N - 1;

const SGStrengthPreset sg_strength_presets[] = {
    { 1, 1 }, // Weak: window=5,  order=3
    { 2, 0 }, // Medium: window=7,  order=2
    { 4, 0 }, // Strong: window=11, order=2
};


// RequiredVersion / InitializePlugin は main.cpp に移設 (バージョン判定を実装)

EXTERN_C __declspec(dllexport) void InitializeLogger(LOG_HANDLE* handle) {
    logger = handle;
}

EXTERN_C __declspec(dllexport) void InitializeConfig(CONFIG_HANDLE* handle) {
    config = handle;
}

EXTERN_C __declspec(dllexport) void UninitializePlugin() {
    cv::destroyAllWindows();
}

MainFrame::MainFrame(HINSTANCE hInst, HOST_APP_TABLE* host, EDIT_HANDLE* edit_handle)
    : m_hInst(hInst)
    , m_host(host)
{
    // メンバ変数にハンドル渡す
    m_edit_handle = edit_handle;

    // AviUtl2 のテーマカラーを読み込む (InitializeConfig より後に呼ばれる保証あり)
    m_colors.Load(config);

    // モデルファイルのパスを設定
    m_tracker.SetModelDir(utils::get_model_dir(m_hInst));

    // 自身のウィンドウを作成
    WNDCLASSEXW wcex = {};
    wcex.cbSize = sizeof(WNDCLASSEX);
    wcex.lpszClassName = constants::WindowName;
    wcex.lpfnWndProc = wnd_proc;
    wcex.hInstance = m_hInst;
    wcex.hbrBackground = CreateSolidBrush(AviUtl2ColorToColorRef(m_colors.background));
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    if (!RegisterClassEx(&wcex)) {
        return;
    }
    m_hwnd = CreateWindowEx(
        0,
        constants::WindowName,
        constants::WindowName,
        WS_POPUP, // 親ウィンドウの指定無しでWS_CHILDが作れないので一旦WS_POPUPで作成しています
        CW_USEDEFAULT, CW_USEDEFAULT, 320, CW_USEDEFAULT,
        nullptr,
        nullptr,
        hInst,
        this); // wnd_proc で、this をWM_NCCREATE で回収して保存する
    if (!m_hwnd) {
        return;
    }
    // UI 構築
    CreateControls();
}

// 操作系ボタンをまとめて有効/無効化する
// (cv::waitKey等のメッセージポンプ経由の再入を防ぐため、OSレベルでクリックイベント自体を発生させないようにする)
static void EnableOperationButtons(HWND hwnd, BOOL enable) {
    static const IDC_Button targets[] = {
        IDC_Button::RangeSet,
        IDC_Button::RangeClear,
        IDC_Button::Pretrack,
        IDC_Button::SelectObject,
        IDC_Button::Analyze,
        IDC_Button::EditResult,
        IDC_Button::ViewResult,
        IDC_Button::ClearResult,
        IDC_Button::NumericData,
        IDC_Button::InsertObject,
    };
    for (auto id : targets) {
        EnableWindow(GetDlgItem(hwnd, (int)id), enable);
    }
    // Export Object File 等のポップアップメニューを出す File ボタン、Info ボタンも一緒に無効化
    EnableWindow(GetDlgItem(hwnd, (int)IDC_Toolbar::File), enable);
    EnableWindow(GetDlgItem(hwnd, (int)IDC_Toolbar::Info), enable);
}

static void UpdateRangeLabel(HWND hwnd, const Tracker& t) {
    wchar_t buf[64] = L"Frame: -";
    if (t.RangeIsSet()) swprintf_s(buf, L"Frame: %d ~ %d", t.RangeStart(), t.RangeEnd());
    SetWindowText(GetDlgItem(hwnd, (int)IDC_Button::RangeFrames), buf);
}

static bool IsRangeChanged(const Tracker& t, const RangeResult& r) {
    return r.start != t.RangeStart() || r.end != t.RangeEnd();
}

// 結果が破棄される場合、続行確認
static bool ConfirmDiscard(HWND hwnd, const Tracker& t, const RangeResult& r) {
    if (!t.HasResult() || !IsRangeChanged(t, r)) return true;
    return MessageBoxW(hwnd,
        config->translate(config, L"The tracking results will be discarded.\nDo you want to continue?"),
        L"Operation Error", MB_YESNO | MB_ICONWARNING) == IDYES;
}

// 範囲を確定 (false なら呼び出し元の処理を中止)
static bool ApplyRange(HWND hwnd, Tracker& t, const RangeResult& r) {
    bool reselect = t.NeedsReselect(r);
    if (reselect) {
        if (MessageBoxW(hwnd,
            config->translate(config, L"The analysis range has changed.\nDo you want to run Select Object again?"),
            L"Operation Error", MB_YESNO | MB_ICONWARNING) != IDYES) return false;
    } else if (!ConfirmDiscard(hwnd, t, r)) {
        return false;
    }
    t.CommitRange(r);
    UpdateRangeLabel(hwnd, t);
    // Select Object を開く
    if (reselect) PostMessage(hwnd, WM_COMMAND, MAKEWPARAM((int)IDC_Button::SelectObject, BN_CLICKED), 0);
    return !reselect;
}

// IDYES: 現在の範囲に更新, IDNO: 確定範囲のまま, IDCANCEL: 中止
static int AskRangeUpdate(HWND hwnd, const Tracker& t, const RangeResult& cur) {
    wchar_t msg[512];
    swprintf_s(msg, L"%ls\n\nSet: %d ~ %d\nCurrent: %d ~ %d",
        config->translate(config, L"The analysis range has changed.\nDo you want to update to the current range?\n(Yes: update and discard results / No: keep the set range)"),
        t.RangeStart(), t.RangeEnd(), cur.start, cur.end);
    return MessageBoxW(hwnd, msg, L"Operation Error", MB_YESNOCANCEL | MB_ICONWARNING);
}

// 範囲が未設定の場合、現在の範囲で確定してよいか確認
static bool ConfirmUnsetRange(HWND hwnd, Tracker& t, const RangeResult& cur) {
    wchar_t msg[256];
    swprintf_s(msg, L"%ls\n\nFrame: %d ~ %d",
        config->translate(config, L"The analysis range is not set.\nDo you want to continue with the current range?"),
        cur.start, cur.end);
    if (MessageBoxW(hwnd, msg, L"Operation Error", MB_YESNO | MB_ICONWARNING) != IDYES) return false;
    return ApplyRange(hwnd, t, cur);
}

// Select Object 前の範囲確認
static bool PrepareSelect(HWND hwnd, Tracker& t, EDIT_HANDLE* edit) {
    RangeResult cur = t.GetSelectRange(edit);
    if (!t.RangeIsSet()) {
        if (!t.HasResult()) return true;
        if (!ConfirmDiscard(hwnd, t, cur)) return false;
    } else {
        if (!IsRangeChanged(t, cur)) return true;
        int answer = AskRangeUpdate(hwnd, t, cur);
        if (answer != IDYES) return answer == IDNO;
    }
    // 直後に選び直すので案内は不要
    t.CommitRange(cur);
    UpdateRangeLabel(hwnd, t);
    return true;
}

// Analyze 前の範囲確認
static bool PrepareAnalyze(HWND hwnd, Tracker& t, EDIT_HANDLE* edit) {
    RangeResult cur = t.GetSelectRange(edit);
    if (!t.RangeIsSet()) return !t.HasSelection() || ConfirmUnsetRange(hwnd, t, cur);
    if (!IsRangeChanged(t, cur)) return true;
    int answer = AskRangeUpdate(hwnd, t, cur);
    if (answer != IDYES) return answer == IDNO;
    return ApplyRange(hwnd, t, cur);
}

// Edit Result 前の範囲確認 (結果があれば結果の範囲で編集)
static bool ConfirmRange(HWND hwnd, Tracker& t, EDIT_HANDLE* edit) {
    RangeResult cur = t.GetSelectRange(edit);
    if (!t.RangeIsSet()) return t.HasResult() || !t.HasSelection() || ConfirmUnsetRange(hwnd, t, cur);
    if (!IsRangeChanged(t, cur)) return true;
    wchar_t msg[256];
    swprintf_s(msg, L"%ls\n\nSet: %d ~ %d\nCurrent: %d ~ %d",
        config->translate(config, L"The analysis range has changed.\nAre you sure you want to continue?"),
        t.RangeStart(), t.RangeEnd(), cur.start, cur.end);
    return MessageBoxW(hwnd, msg, L"Operation Error", MB_YESNO | MB_ICONWARNING) == IDYES;
}

// コンボボックスの現在選択されている項目の文字列を数値として取得する
static int GetComboIntValue(HWND hCombo) {
    wchar_t buf[32] = L"0";
    int sel = (int)SendMessage(hCombo, CB_GETCURSEL, 0, 0);
    SendMessage(hCombo, CB_GETLBTEXT, sel, (LPARAM)buf);
    return _wtoi(buf);
}

// Smooth チェックボックス・Window/Polyorder コンボから、SGフィルタの設定を取得する
static void GetSmoothSettings(HWND hwnd, bool& enable, int& window, int& polyorder) {
    enable = (bool)GetWindowLongPtr(GetDlgItem(hwnd, (int)IDC_Button::SmoothEnable), GWLP_USERDATA);
    window = GetComboIntValue(GetDlgItem(hwnd, (int)IDC_Button::SgWindowCombo));
    polyorder = GetComboIntValue(GetDlgItem(hwnd, (int)IDC_Button::SgOrderCombo));
}

// Window > Polyorder のとき例外とする
static bool ValidateSmoothSettings(HWND hwnd, bool enable, int window, int polyorder) {
    if (!enable || polyorder < window) return true;
    MessageBoxW(hwnd,
        config->translate(config, L"Polyorder must be smaller than Window."),
        L"Operation Error", MB_OK | MB_ICONWARNING);
    return false;
}

// 出力タイプを取得し、未実装なら false
static bool GetInsertType(HWND hwnd, InsertType& type, bool allowSelected = false) {
    type = static_cast<InsertType>(SendMessage(GetDlgItem(hwnd, (int)IDC_Button::InsertTypeCombo), CB_GETCURSEL, 0, 0));
    if (type == InsertType::GRAPHIC || type == InsertType::SUB_FILTER || type == InsertType::FILTER_EFFECT) return true;
    if (allowSelected && (type == InsertType::UPDATE_SO || type == InsertType::CREATE_NEW_SO)) return true;
    MessageBoxW(hwnd,
        config->translate(config, L"This type is not implemented yet."),
        L"Operation Error", MB_OK | MB_ICONWARNING);
    return false;
}

LRESULT CALLBACK MainFrame::wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    MainFrame* self = nullptr;

    // WM_NCCREATE は lparam に this が入ってくる一番最初のメッセージ
    if (message == WM_NCCREATE) {

        // CREATESTRUCT::lpCreateParams が CreateWindowEx の最後の引数 = this
        // WM_NCCREATE 時、lparam は CREATESTRUCT 構造体へのポインタとなっている。
        // そのメンバ lpCreateParams（void*型）に、CreateWindowEx の第12引数（this）が入っているため、MainFrame* にキャストして取り出す。
        self = static_cast<MainFrame*>(reinterpret_cast<CREATESTRUCT*>(lparam)->lpCreateParams);

        // HWND に this を紐付けて this を GWLP_USERDATA に格納
        // 第3引数はLONG_PTRのため、cast
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));

        self->m_hwnd = hwnd; // この時点でまだ m_hwnd に入っていないので手動でセット

    } else {
        // WM_NCCREATE 以降は保存した値を取り出すだけ
        self = reinterpret_cast<MainFrame*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }

    // WM_NCCREATE より前のメッセージ（WM_GETMINMAXINFO等）は
    // まだ保存していないので self が nullptr になる -> DefWindowProc に流す
    if (!self) return DefWindowProc(hwnd, message, wparam, lparam);

    switch (message) {
        case WM_SIZE:
            self->Relayout();
            return 0;
        case WM_MOUSEWHEEL:
            self->ScrollTo(self->m_scroll - GET_WHEEL_DELTA_WPARAM(wparam) * self->m_rowStep * 2 / WHEEL_DELTA);
            return 0;
        case WM_HSCROLL:
        case WM_VSCROLL: {
            // lparam がなければ画面のスクロールバー
            if (message == WM_VSCROLL && !lparam) {
                self->OnScrollBar(LOWORD(wparam));
                return 0;
            }
            if ((HWND)lparam == GetDlgItem(hwnd, (int)IDC_Button::HueTrackbar)) {
                self->m_hueValue = static_cast<int>(SendMessage((HWND)lparam, TBM_GETPOS, 0, 0));
                wchar_t buffer[16];
                swprintf_s(buffer, L"%d", self->m_hueValue);
                SetWindowText(GetDlgItem(hwnd, (int)IDC_Button::HueValue), buffer);
            }
            if ((HWND)lparam == GetDlgItem(hwnd, (int)IDC_Button::ScaleTrackbar)) {
                int pos = static_cast<int>(SendMessage((HWND)lparam, TBM_GETPOS, 0, 0));
                double k = pos / 100.0;
                wchar_t buffer[16];
                if (k >= 1.01) {
                    self->m_wndScale = 1.01;
                    wcscpy_s(buffer, L"--");
                } else {
                    self->m_wndScale = k;
                    swprintf_s(buffer, L"%.2f", k);
                }
                SetWindowText(GetDlgItem(hwnd, (int)IDC_Button::WndScale), buffer);
            }
            break;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN:
            return ownerdraw::OnCtlColor(wparam, self->m_colors);
        case WM_DRAWITEM:
            return ownerdraw::OnDrawItem(lparam, self->m_colors);
        case WM_APP_ANALYZE_DONE:
            // ProgressDlgからの、バックグラウンド解析完了通知
            logger->info(logger, L"MainFrame: WM_APP_ANALYZE_DONE received");
            EnableOperationButtons(hwnd, TRUE);
            return 0;
        case WM_APP_NUMERIC_DATA_CLOSED:
            // NumericDataDlgが閉じられた通知
            EnableOperationButtons(hwnd, TRUE);
            return 0;
        case WM_APP_EDITRESULT_CLOSED:
            // EditResultが閉じられた通知
            EnableOperationButtons(hwnd, TRUE);
            return 0;
        case WM_APP_HUE_CHANGED: {
            // EditResult の Hue を反映
            self->m_hueValue = static_cast<int>(wparam);
            SendMessage(GetDlgItem(hwnd, (int)IDC_Button::HueTrackbar), TBM_SETPOS, TRUE, self->m_hueValue);
            SetWindowText(GetDlgItem(hwnd, (int)IDC_Button::HueValue), std::to_wstring(self->m_hueValue).c_str());
            return 0;
        }
        case WM_APP_PRETRACK_CLOSED:
            // PreTrackが閉じられた通知
            EnableOperationButtons(hwnd, TRUE);
            return 0;
        case WM_COMMAND:
            // ツールバー・メニューからのコマンド
            switch (static_cast<IDC_Menu>(LOWORD(wparam))) {
                case IDC_Menu::ExportCSV:
                    // TODO: CSV エクスポート
                    return 0;
                case IDC_Menu::ExportObject:
                {
                    EnableOperationButtons(hwnd, FALSE);
                    if (!self->m_tracker.HasResult()) {
                        MessageBoxW(hwnd, config->translate(config, L"No track data to save!"), L"Operation Error", MB_OK | MB_ICONWARNING);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }

                    InsertType type;
                    bool smoothEnable; int smoothWindow, smoothPolyorder;
                    GetSmoothSettings(hwnd, smoothEnable, smoothWindow, smoothPolyorder);
                    if (!GetInsertType(hwnd, type) || !ValidateSmoothSettings(hwnd, smoothEnable, smoothWindow, smoothPolyorder)) {
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }

                    wchar_t filepath[MAX_PATH] = L"tracking.object";
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"ObjectFile (*.object)\0*.object\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = filepath;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.lpstrDefExt = L"object";
                    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
                    if (!GetSaveFileNameW(&ofn)) {
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }

                    bool ignoreAspectRatio = (bool)GetWindowLongPtr(GetDlgItem(hwnd, (int)IDC_Button::IgnoreAspectRatio), GWLP_USERDATA);
                    bool invertPosition = (bool)GetWindowLongPtr(GetDlgItem(hwnd, (int)IDC_Button::InvertPosition), GWLP_USERDATA);
                    bool ok = InsertObject::ExportToFile(
                        self->m_tracker.Results(),
                        self->m_tracker.Found(),
                        self->m_tracker.RangeStart(),
                        self->m_edit_handle,
                        filepath,
                        ignoreAspectRatio,
                        invertPosition,
                        type,
                        smoothEnable,
                        smoothWindow,
                        smoothPolyorder
                    );
                    if (!ok) {
                        MessageBox(hwnd, TEXT("Failed to save Alias"), TEXT("Operation Error"), MB_OK);
                    }
                    EnableOperationButtons(hwnd, TRUE);
                    return 0;
                }
                default:
                    break;
            }
            // File ボタン -> ボタン直下にポップアップメニューを表示
            if (LOWORD(wparam) == (UINT)IDC_Toolbar::File) {
                HWND hBtn = (HWND)lparam;
                RECT rc;
                GetWindowRect(hBtn, &rc);
                HMENU hPopup = CreatePopupMenu();
                // AppendMenuW(hPopup, MF_STRING, (UINT_PTR)IDC_Menu::ExportCSV,    L"Export CSV...");
                AppendMenuW(hPopup, MF_STRING, (UINT_PTR)IDC_Menu::ExportObject, L"Export Object File");
                TrackPopupMenu(hPopup, TPM_LEFTALIGN | TPM_TOPALIGN, rc.left, rc.bottom, 0, hwnd, nullptr);
                DestroyMenu(hPopup);
                SetFocus(nullptr);
                return 0;
            }
            // Info
            if (LOWORD(wparam) == (UINT)IDC_Toolbar::Info) {
                EnableOperationButtons(hwnd, FALSE);

                std::wstring content =
                    std::wstring(L"Version: ") + constants::version +
                    L"\n"
                    L"Developer: MaverickTse, Mr-Ojii, nullru"
                    L"\n\n"
                    L"Source Code:"
                    L"\n"
                    L"<A HREF=\"https://github.com/nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2\">nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2</A>"
                    L"\n\n"
                    L"LICENSE: "
                    L"<A HREF=\"https://github.com/nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2/blob/master/LICENSE\">MIT</A>";


                TASKDIALOGCONFIG tdc = {};
                tdc.cbSize = sizeof(tdc);
                tdc.hwndParent = hwnd;
                tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_ENABLE_HYPERLINKS;
                tdc.pszWindowTitle = L"Info";
                tdc.pszMainIcon = TD_INFORMATION_ICON;
                tdc.pszMainInstruction = constants::WindowName;
                tdc.pszContent = content.c_str();
                tdc.pfCallback = [](HWND hDlg, UINT msg, WPARAM wp, LPARAM lp, LONG_PTR) -> HRESULT {
                    if (msg == TDN_HYPERLINK_CLICKED) {
                        ShellExecuteW(hDlg, L"open", (LPCWSTR)lp, nullptr, nullptr, SW_SHOWNORMAL);
                    }
                    return S_OK;
                };
                TaskDialogIndirect(&tdc, nullptr, nullptr, nullptr);

                SetFocus(nullptr);
                EnableOperationButtons(hwnd, TRUE);
                return 0;
            }
            // ウィンドウコントロールからのコマンド
            switch (static_cast<IDC_Button>(LOWORD(wparam))) {
                case IDC_Button::HeaderAnalyze:
                case IDC_Button::HeaderLegacy:
                case IDC_Button::HeaderInsert:
                case IDC_Button::HeaderSmooth:
                    self->ToggleSection(static_cast<IDC_Button>(LOWORD(wparam)));
                    SetFocus(nullptr);
                    return 0;
                case IDC_Button::InvertPosition:
                case IDC_Button::IgnoreAspectRatio:
                case IDC_Button::SmoothEnable: {
                    HWND hBtn = (HWND)lparam;
                    int state = (int)GetWindowLongPtr(hBtn, GWLP_USERDATA);
                    SetWindowLongPtr(hBtn, GWLP_USERDATA, (LONG_PTR)!state);
                    InvalidateRect(hBtn, nullptr, TRUE);
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::SgStrengthCombo: {
                    if (HIWORD(wparam) != CBN_SELCHANGE) return 0;

                    HWND hCombo = (HWND)lparam;
                    int strengthSel = (int)SendMessage(hCombo, CB_GETCURSEL, 0, 0);
                    HWND hWindowCombo = GetDlgItem(hwnd, (int)IDC_Button::SgWindowCombo);
                    HWND hOrderCombo  = GetDlgItem(hwnd, (int)IDC_Button::SgOrderCombo);

                    bool isDetail = (strengthSel == SG_STRENGTH_DETAIL_INDEX);
                    EnableWindow(hWindowCombo, isDetail);
                    EnableWindow(hOrderCombo, isDetail);

                    if (!isDetail) {
                        SendMessage(hWindowCombo, CB_SETCURSEL, sg_strength_presets[strengthSel].windowIndex, 0);
                        SendMessage(hOrderCombo, CB_SETCURSEL, sg_strength_presets[strengthSel].orderIndex, 0);
                    }
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::RangeCombo: {
                    if (HIWORD(wparam) != CBN_SELCHANGE) return 0;
                    self->m_tracker.SetRangeMode((int)SendMessage((HWND)lparam, CB_GETCURSEL, 0, 0));
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::InsertTypeCombo:
                    if (HIWORD(wparam) == CBN_SELCHANGE) SetFocus(nullptr);
                    return 0;
                case IDC_Button::RangeSet:
                {
                    ApplyRange(hwnd, self->m_tracker, self->m_tracker.GetSelectRange(self->m_edit_handle));
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::RangeClear:
                    self->m_tracker.ClearRange();
                    UpdateRangeLabel(hwnd, self->m_tracker);
                    SetFocus(nullptr);
                    return 0;
                case IDC_Button::EditResult:
                {
                    if (!ConfirmRange(hwnd, self->m_tracker, self->m_edit_handle)) {
                        SetFocus(nullptr);
                        return 0;
                    }
                    EnableOperationButtons(hwnd, FALSE);
                    // 閉じると WM_APP_EDITRESULT_CLOSED でボタンが戻る
                    int method = static_cast<int>(SendMessage(GetDlgItem(hwnd, (int)IDC_Button::TrackingMethodCombo), CB_GETCURSEL, 0, 0));
                    if (!EditResult::Create(hwnd, &self->m_tracker, self->m_hInst, self->m_edit_handle, self->m_hueValue, self->m_wndScale, method)) {
                        EnableOperationButtons(hwnd, TRUE);
                    }
                    UpdateRangeLabel(hwnd, self->m_tracker);
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::ViewResult:
                {
                    EnableOperationButtons(hwnd, FALSE);
                    if (!self->m_tracker.HasResult()) {
                        MessageBoxA(nullptr, "No tracking result found", "Operation Error", MB_OK);
                        SetFocus(nullptr);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }
                    self->m_tracker.ShowResultWindow(self->m_edit_handle, self->m_wndScale);
                    SetFocus(nullptr);
                    EnableOperationButtons(hwnd, TRUE);
                    return 0;
                }
                case IDC_Button::Pretrack:
                {
                    EnableOperationButtons(hwnd, FALSE);
                    if (!PreTrack::Create(hwnd, &self->m_tracker, self->m_hInst, self->m_edit_handle, self->m_wndScale, PreTrackMode::Main)) {
                        EnableOperationButtons(hwnd, TRUE);
                    }
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::SelectObject:
                {
                    if (!PrepareSelect(hwnd, self->m_tracker, self->m_edit_handle)) {
                        SetFocus(nullptr);
                        return 0;
                    }
                    EnableOperationButtons(hwnd, FALSE);
                    logger->info(logger, L"SelectObject: start");
                    self->m_tracker.SelectObject(self->m_edit_handle, self->m_hueValue, self->m_wndScale);
                    UpdateRangeLabel(hwnd, self->m_tracker);
                    SetFocus(nullptr);
                    EnableOperationButtons(hwnd, TRUE);
                    return 0;
                }
                case IDC_Button::Analyze:
                {
                    if (!PrepareAnalyze(hwnd, self->m_tracker, self->m_edit_handle)) {
                        SetFocus(nullptr);
                        return 0;
                    }
                    EnableOperationButtons(hwnd, FALSE);
                    int sel = SendMessage(GetDlgItem(hwnd, (int)IDC_Button::TrackingMethodCombo),
                         CB_GETCURSEL, 0, 0);
                    auto method = static_cast<TrackingMethod>(sel);
                    if (self->m_tracker.Analyze(self->m_edit_handle, method)) {
                        // 解析中プログレスバー
                        ProgressDlg::Create(hwnd, &self->m_tracker, self->m_hInst, track_method[sel]);
                    }
                    SetFocus(nullptr);
                    // Analyzeはバックグラウンドスレッドで継続するため、m_analyzingが解除されるまではボタンを戻さない
                    if (!self->m_tracker.m_analyzing) {
                        EnableOperationButtons(hwnd, TRUE);
                    }
                    return 0;
                }
                case IDC_Button::NumericData:
                {
                    EnableOperationButtons(hwnd, FALSE);
                    if (!self->m_tracker.HasResult()) {
                        MessageBoxW(hwnd, config->translate(config, L"No track data."), L"Operation Error", MB_OK | MB_ICONWARNING);
                        SetFocus(nullptr);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }
                    bool smoothEnable; int smoothWindow, smoothPolyorder;
                    GetSmoothSettings(hwnd, smoothEnable, smoothWindow, smoothPolyorder);
                    if (!ValidateSmoothSettings(hwnd, smoothEnable, smoothWindow, smoothPolyorder)) {
                        SetFocus(nullptr);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }

                    std::vector<double> x, y, width, height, smoothX, smoothY, smoothWidth, smoothHeight;
                    InsertObject::ComputeSmoothPreview(
                        self->m_tracker.Results(), self->m_tracker.Found(),
                        smoothEnable, smoothWindow, smoothPolyorder,
                        x, y, width, height, smoothX, smoothY, smoothWidth, smoothHeight);

                    // Numeric Dataウィンドウが開いている間は操作系ボタンを無効化したままにし、
                    // WM_APP_NUMERIC_DATA_CLOSED(ウィンドウ破棄時の通知)で解除する
                    NumericDataDlg::Create(hwnd, self->m_hInst, self->m_tracker.RangeStart(), x, y, width, height, smoothX, smoothY, smoothWidth, smoothHeight);
                    SetFocus(nullptr);
                    return 0;
                }
                case IDC_Button::InsertObject:
                {
                    EnableOperationButtons(hwnd, FALSE);
                    if (!self->m_tracker.HasResult()) {
                        MessageBoxW(hwnd, config->translate(config, L"No track data."), L"Operation Error", MB_OK | MB_ICONWARNING);
                        SetFocus(nullptr);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }
                    bool ignoreAspectRatio = (bool)GetWindowLongPtr(GetDlgItem(hwnd, (int)IDC_Button::IgnoreAspectRatio), GWLP_USERDATA);
                    bool invertPosition = (bool)GetWindowLongPtr(GetDlgItem(hwnd, (int)IDC_Button::InvertPosition), GWLP_USERDATA);
                    InsertType type;
                    bool smoothEnable; int smoothWindow, smoothPolyorder;
                    GetSmoothSettings(hwnd, smoothEnable, smoothWindow, smoothPolyorder);
                    if (!GetInsertType(hwnd, type, true) || !ValidateSmoothSettings(hwnd, smoothEnable, smoothWindow, smoothPolyorder)) {
                        SetFocus(nullptr);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }
                    if (type == InsertType::UPDATE_SO || type == InsertType::CREATE_NEW_SO) {
                        bool noRoom = false;
                        auto apply = [&](bool createNew) {
                            return InsertObject::ApplyToSelected(
                                self->m_tracker.Results(), self->m_tracker.Found(), self->m_tracker.RangeStart(),
                                self->m_edit_handle, ignoreAspectRatio, invertPosition,
                                smoothEnable, smoothWindow, smoothPolyorder, createNew, noRoom);
                        };
                        const wchar_t* error = apply(type == InsertType::CREATE_NEW_SO);
                        // 拡張できないときは複製して配置するか確認
                        if (error && noRoom) {
                            int answer = MessageBoxW(hwnd,
                                config->translate(config, L"There is not enough space to extend the selected object.\nDo you want to place it as Create New from Selected Object?"),
                                L"Operation Error", MB_YESNO | MB_ICONWARNING);
                            error = answer == IDYES ? apply(true) : nullptr;
                        }
                        if (error) MessageBoxW(hwnd, config->translate(config, error), L"Operation Error", MB_OK | MB_ICONWARNING);
                        SetFocus(nullptr);
                        EnableOperationButtons(hwnd, TRUE);
                        return 0;
                    }
                    bool ok = InsertObject::Insert(
                        self->m_tracker.Results(),
                        self->m_tracker.Found(),
                        self->m_tracker.RangeStart(),
                        self->m_edit_handle,
                        ignoreAspectRatio,
                        invertPosition,
                        type,
                        smoothEnable,
                        smoothWindow,
                        smoothPolyorder
                    );
                    if (!ok)
                        MessageBoxW(hwnd,
                            L"Failed to insert object.",
                            L"Operation Error", MB_OK | MB_ICONERROR);
                    SetFocus(nullptr);
                    EnableOperationButtons(hwnd, TRUE);
                    return 0;
                }
                case IDC_Button::ClearResult:
                {
                    EnableOperationButtons(hwnd, FALSE);
                    self->m_tracker.Clear();
                    UpdateRangeLabel(hwnd, self->m_tracker);
                    MessageBoxW(hwnd, L"Selection states, results and image cache reseted", L"INFO", MB_OK);
                    EnableOperationButtons(hwnd, TRUE);
                    return 0;
                }
                default:
                    break;
            }
            break;
    }
    return DefWindowProc(hwnd, message, wparam, lparam);
}
