#include "mainframe.hpp"
#include "ownerdraw.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include <winuser.h>
#include <cmath>
#include <algorithm>
#include <string>

extern LOG_HANDLE*    logger;
extern CONFIG_HANDLE* config;


constexpr const wchar_t* sg_window_options[] = { L"3", L"5", L"7", L"9", L"11" };
constexpr int SG_WINDOW_N = sizeof(sg_window_options) / sizeof(sg_window_options[0]);

constexpr const wchar_t* sg_order_options[] = { L"2", L"3", L"4" };
constexpr int SG_ORDER_N = sizeof(sg_order_options) / sizeof(sg_order_options[0]);

void MainFrame::CreateControls() {
    // File ボタン（クリックでポップアップメニュー）
    // Options ボタン（クリックで設定ウィンドウ）
    // ボタン幅は均等に並べる（各145px）
    // 色情報の取得
    m_colors.background       = m_colors.background;
    m_colors.buttonBody       = config->get_color_code(config, "ButtonBody");
    m_colors.buttonBodyPress  = config->get_color_code(config, "ButtonBodyPress");
    m_colors.buttonBodyHover  = config->get_color_code(config, "ButtonBodyHover");
    m_colors.buttonBodyDisable = config->get_color_code(config, "ButtonBodyDisable");
    m_colors.text             = config->get_color_code(config, "Text");
    m_colors.textDisable      = config->get_color_code(config, "TextDisable");

    // AviUtl2側が「拡大サイズ表示」の時だけ、config->get_font_info/get_layout_sizeの戻り値が
    // 実DPI/96の比率で既に拡大されて返ってくる。その場合だけ、自前で決め打ちしている
    // 座標・サイズも同じ比率でスケールしないと、文字だけ大きくなりレイアウトが崩れる。
    bool high_dpi = utils::is_high_dpi_mode(m_hInst);
    UINT dpi = GetDpiForWindow(m_hwnd);
    auto DIP = [high_dpi, dpi](int dip) { return high_dpi ? utils::FromDIP(dip, dpi) : dip; };

    // フォント情報の取得とフォント作成
    FONT_INFO* font_info = config->get_font_info(config, "Control");
    LOGFONT logfont = {};
    logfont.lfHeight = -static_cast<int>(font_info->size * 96 / 72);
    logfont.lfCharSet = DEFAULT_CHARSET;
    logfont.lfOutPrecision = OUT_DEFAULT_PRECIS;
    logfont.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    logfont.lfQuality = DEFAULT_QUALITY;
    logfont.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    wcscpy_s(logfont.lfFaceName, LF_FACESIZE, font_info->name);
    HFONT hfont = CreateFontIndirect(&logfont);

    int item_height = config->get_layout_size(config, "SettingItemHeight");
    int y_pos = DIP(10);

    // ラベル等にホバーで説明を出すためのツールチップ
    HWND hwndTip = CreateWindowEx(
        WS_EX_TOPMOST,
        TOOLTIPS_CLASS, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        m_hwnd, nullptr, m_hInst, nullptr);
    SendMessage(hwndTip, TTM_SETMAXTIPWIDTH, 0, DIP(300));
    auto AddTooltip = [hwndTip, this](HWND target, const wchar_t* text) {
        TOOLINFOW ti = {};
        ti.cbSize   = sizeof(ti);
        ti.uFlags   = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd     = m_hwnd;
        ti.uId      = reinterpret_cast<UINT_PTR>(target);
        ti.lpszText = const_cast<LPWSTR>(text);
        SendMessage(hwndTip, TTM_ADDTOOL, 0, (LPARAM)&ti);
    };

    // メニューバーが使えなかったので、代替
    // File ボタン
    HWND button_file = CreateWindowEx(
        0, WC_BUTTON, L"File",
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(75), item_height,
        m_hwnd, (HMENU)IDC_Toolbar::File, m_hInst, nullptr);
    SendMessage(button_file, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Info ボタン
    HWND button_info = CreateWindowEx(
        0, WC_BUTTON, L"Info",
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(95), y_pos, DIP(75), item_height,
        m_hwnd, (HMENU)IDC_Toolbar::Info, m_hInst, nullptr);
    SendMessage(button_info, WM_SETFONT, (WPARAM)hfont, TRUE);

    // 以降の縦位置は Relayout で決定
    m_layoutTop = y_pos;
    m_rowStep   = item_height + DIP(5);
    m_headerGap = DIP(5);
    y_pos = 0;

    // Range
    HWND label_range = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Range"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(100), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_range, WM_SETFONT, (WPARAM)hfont, TRUE);

    HWND combo_range = CreateWindowEx(
        0,
        WC_COMBOBOX,
        nullptr,
        WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        DIP(95), y_pos, DIP(180), DIP(200),
        m_hwnd,
        (HMENU)IDC_Button::RangeCombo,
        m_hInst,
        nullptr);
    SendMessage(combo_range, WM_SETFONT, (WPARAM)hfont, TRUE);
    for (int i = 0; i < RANGE_MODE_N; i++) {
        SendMessage(combo_range, CB_ADDSTRING, 0, (LPARAM)range_mode[i]);
    }
    SendMessage(combo_range, CB_SETCURSEL, 1, 0); // Default to Selected Range

    HWND button_range_set = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Set"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::RangeSet,
        m_hInst,
        nullptr);
    SendMessage(button_range_set, WM_SETFONT, (WPARAM)hfont, TRUE);

    HWND label_range_frames = CreateWindowEx(
        0,
        WC_STATIC,
        L"Frame: -",
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::RangeFrames,
        m_hInst,
        nullptr);
    SendMessage(label_range_frames, WM_SETFONT, (WPARAM)hfont, TRUE);

    HWND button_range_clear = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Clear Range"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::RangeClear,
        m_hInst,
        nullptr);
    SendMessage(button_range_clear, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Tracking Method ラベルを作成
    HWND label_track = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Method"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(100), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_track, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Tracking Method コンボボックスを作成
    HWND combo_track = CreateWindowEx(
        0,
        WC_COMBOBOX,
        nullptr,
        WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        DIP(95), y_pos, DIP(180), DIP(200), // ドロップダウンが開くように高さを大きめに確保
        m_hwnd,
        (HMENU)IDC_Button::TrackingMethodCombo,
        m_hInst,
        nullptr);
    SendMessage(combo_track, WM_SETFONT, (WPARAM)hfont, TRUE);
    for (int i = 0; i < METHOD_N; i++) {
        SendMessage(combo_track, CB_ADDSTRING, 0, (LPARAM)track_method[i]);
    }
    SendMessage(combo_track, CB_SETCURSEL, 2, 0); // Default to CSRT

    // Hueラベルを作成
    HWND label_hue = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Hue"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP | SS_NOTIFY,
        DIP(10), y_pos, DIP(80), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_hue, WM_SETFONT, (WPARAM)hfont, TRUE);
    AddTooltip(label_hue, L"EN: Specifies the hue of the rectangle displayed in Object Selection and View Result.\r\nJA: Object SelectionやView Resultで表示される矩形の色相を指定します。");

    // Hueトラックバーを作成
    HWND trackbar_hue = CreateWindowEx(
        0,
        TRACKBAR_CLASS,
        L"Hue",
        WS_VISIBLE | WS_CHILD,
        DIP(95), y_pos, DIP(180), item_height,
        m_hwnd,
        (HMENU)IDC_Button::HueTrackbar,
        m_hInst,
        nullptr);
    SendMessage(trackbar_hue, TBM_SETRANGE, (WPARAM)TRUE, (LPARAM)MAKELONG(0, 359));
    SendMessage(trackbar_hue, TBM_SETPOS, (WPARAM)TRUE, (LPARAM)m_hueValue);
    SendMessage(trackbar_hue, WM_SETFONT, (WPARAM)hfont, TRUE);
    AddTooltip(trackbar_hue, L"EN: Specifies the hue of the rectangle displayed in Object Selection and View Result.\r\nJA: Object SelectionやView Resultで表示される矩形の色相を指定します。");

    // Hue数値表示を作成
    HWND hue_value_display = CreateWindowEx(
        0,
        WC_STATIC,
        L"180",
        WS_VISIBLE | WS_CHILD | SS_CENTER,
        DIP(275), y_pos, DIP(40), item_height,
        m_hwnd,
        (HMENU)IDC_Button::HueValue,
        m_hInst,
        nullptr);
    SendMessage(hue_value_display, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Wnd Scaleラベルを作成
    HWND label_scale = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Wnd Scale"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP | SS_NOTIFY,
        DIP(10), y_pos, DIP(80), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_scale, WM_SETFONT, (WPARAM)hfont, TRUE);
    AddTooltip(label_scale, L"EN: This is the window scale of Select Object / View Result window. \r\nYou can select a value from 0.00 to 1.00. If you select track bar as far right(--), it becomes disabled.\r\nThe trackbar in View Result can become extremely small, because this plugin forcibly overrides the window size from outside. Please be careful when using this in View Result.\r\nJA: Select Object / View Result で表示されるウィンドウの表示倍率を設定します。\r\n0.00~1.00 の範囲で指定できます。一番右(--)で無効になります。\r\n外部から強制的に画面サイズを変更している関係上、View Result でトラックバーが極端に小さくなる不具合があります。View Result で利用する場合は、お気を付けください。");

    // Scaleトラックバーを作成
    // 0~100 が倍率 0.00~1.00、101 は「無効」(既定倍率を使用)を表す
    HWND trackbar_scale = CreateWindowEx(
        0,
        TRACKBAR_CLASS,
        L"Scale",
        WS_VISIBLE | WS_CHILD,
        DIP(95), y_pos, DIP(180), item_height,
        m_hwnd,
        (HMENU)IDC_Button::ScaleTrackbar,
        m_hInst,
        nullptr);
    SendMessage(trackbar_scale, TBM_SETRANGE, (WPARAM)TRUE, (LPARAM)MAKELONG(0, 101));
    SendMessage(trackbar_scale, TBM_SETPOS, (WPARAM)TRUE, (LPARAM)std::lround(m_wndScale * 100));
    SendMessage(trackbar_scale, WM_SETFONT, (WPARAM)hfont, TRUE);
    AddTooltip(trackbar_scale, L"EN: This is the window scale of Select Object / View Result window. \r\nYou can select a value from 0.00 to 1.00. If you select track bar as far right(--), it becomes disabled.\r\nThe trackbar in View Result can become extremely small, because this plugin forcibly overrides the window size from outside. Please be careful when using this in View Result.\r\nJA: Select Object / View Result で表示されるウィンドウの表示倍率を設定します。\r\n0.00~1.00 の範囲で指定できます。一番右(--)で無効になります。\r\n外部から強制的に画面サイズを変更している関係上、View Result でトラックバーが極端に小さくなる不具合があります。View Result で利用する場合は、お気を付けください。");

    // Scale倍率表示を作成
    HWND hue_value_scale = CreateWindowEx(
        0,
        WC_STATIC,
        L"--",
        WS_VISIBLE | WS_CHILD | SS_CENTER,
        DIP(275), y_pos, DIP(40), item_height,
        m_hwnd,
        (HMENU)IDC_Button::WndScale,
        m_hInst,
        nullptr);
    SendMessage(hue_value_scale, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Pretrack ボタンを作成
    HWND button_pre_track= CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Pre-track"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::Pretrack,
        m_hInst,
        nullptr);
    SendMessage(button_pre_track, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Select Object ボタンを作成
    HWND button0 = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Select Object"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::SelectObject,
        m_hInst,
        nullptr);
    SendMessage(button0, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Analyze ボタンを作成
    HWND button1 = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Analyze"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::Analyze,
        m_hInst,
        nullptr);
    SendMessage(button1, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Edit Result ボタンを作成
    HWND button_edit_result = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Edit Result"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::EditResult,
        m_hInst,
        nullptr);
    SendMessage(button_edit_result, WM_SETFONT, (WPARAM)hfont, TRUE);

    // View Result ボタンを作成
    HWND button_view_result = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"View Result"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::ViewResult,
        m_hInst,
        nullptr);
    SendMessage(button_view_result, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Clear Result ボタンを作成
    HWND button2 = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Clear Result"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::ClearResult,
        m_hInst,
        nullptr);
    SendMessage(button2, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Type ラベルを作成
    HWND label_type = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Type"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(80), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_type, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Type コンボボックスを作成
    HWND combo_type = CreateWindowEx(
        0,
        WC_COMBOBOX,
        nullptr,
        WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        DIP(95), y_pos, DIP(300), DIP(200),
        m_hwnd,
        (HMENU)IDC_Button::InsertTypeCombo,
        m_hInst,
        nullptr);
    SendMessage(combo_type, WM_SETFONT, (WPARAM)hfont, TRUE);
    for (int i = 0; i < INSERT_TYPE_N; i++) {
        SendMessage(combo_type, CB_ADDSTRING, 0, (LPARAM)insert_type[i]);
    }
    SendMessage(combo_type, CB_SETCURSEL, 0, 0); // 既定は Graphic

    // Invert Position チェックボックスを作成
    HWND check_invert = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Invert Position"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::InvertPosition,
        m_hInst,
        nullptr);
    SendMessage(check_invert, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Ignore Aspect Ratio チェックボックスを作成
    HWND check_ignore_aspect = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Ignore Aspect Ratio"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::IgnoreAspectRatio,
        m_hInst,
        nullptr);
    SetWindowLongPtr(check_ignore_aspect, GWLP_USERDATA, 1);
    SendMessage(check_ignore_aspect, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Smooth チェックボックスを作成
    HWND check_smooth = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Smooth (Savitzky–Golay filter)"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::SmoothEnable,
        m_hInst,
        nullptr);
    SetWindowLongPtr(check_smooth, GWLP_USERDATA, 0);
    SendMessage(check_smooth, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Strength ラベルを作成
    HWND label_strength = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Strength"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(100), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_strength, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Strength コンボボックスを作成
    HWND combo_strength = CreateWindowEx(
        0,
        WC_COMBOBOX,
        nullptr,
        WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        DIP(95), y_pos, DIP(180), DIP(200), // ドロップダウンが開くように高さを大きめに確保
        m_hwnd,
        (HMENU)IDC_Button::SgStrengthCombo,
        m_hInst,
        nullptr);
    SendMessage(combo_strength, WM_SETFONT, (WPARAM)hfont, TRUE);
    for (int i = 0; i < SG_STRENGTH_N; i++) {
        SendMessage(combo_strength, CB_ADDSTRING, 0, (LPARAM)sg_strength_options[i]);
    }
    constexpr int default_strength_index = 1; // Default to 中
    SendMessage(combo_strength, CB_SETCURSEL, default_strength_index, 0);

    // Window ラベルを作成
    HWND label_window = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Window"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(100), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_window, WM_SETFONT, (WPARAM)hfont, TRUE);

    // window コンボボックスを作成
    HWND combo_window = CreateWindowEx(
        0,
        WC_COMBOBOX,
        nullptr,
        WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        DIP(95), y_pos, DIP(180), DIP(200), // ドロップダウンが開くように高さを大きめに確保
        m_hwnd,
        (HMENU)IDC_Button::SgWindowCombo,
        m_hInst,
        nullptr);
    SendMessage(combo_window, WM_SETFONT, (WPARAM)hfont, TRUE);
    for (int i = 0; i < SG_WINDOW_N; i++) {
        SendMessage(combo_window, CB_ADDSTRING, 0, (LPARAM)sg_window_options[i]);
    }
    SendMessage(combo_window, CB_SETCURSEL, sg_strength_presets[default_strength_index].windowIndex, 0);
    EnableWindow(combo_window, default_strength_index == SG_STRENGTH_DETAIL_INDEX); // 詳細以外は自動設定なので無効化

    // Order ラベルを作成
    HWND label_polyorder = CreateWindowEx(
        0,
        WC_STATIC,
        config->translate(config, L"Polyorder"),
        WS_VISIBLE | WS_CHILD | SS_LEFTNOWORDWRAP,
        DIP(10), y_pos, DIP(100), item_height,
        m_hwnd,
        (HMENU)-1,
        m_hInst,
        nullptr);
    SendMessage(label_polyorder, WM_SETFONT, (WPARAM)hfont, TRUE);

    // polyorder コンボボックスを作成
    HWND combo_polyorder = CreateWindowEx(
        0,
        WC_COMBOBOX,
        nullptr,
        WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
        DIP(95), y_pos, DIP(180), DIP(200), // ドロップダウンが開くように高さを大きめに確保
        m_hwnd,
        (HMENU)IDC_Button::SgOrderCombo,
        m_hInst,
        nullptr);
    SendMessage(combo_polyorder, WM_SETFONT, (WPARAM)hfont, TRUE);
    for (int i = 0; i < SG_ORDER_N; i++) {
        SendMessage(combo_polyorder, CB_ADDSTRING, 0, (LPARAM)sg_order_options[i]);
    }
    SendMessage(combo_polyorder, CB_SETCURSEL, sg_strength_presets[default_strength_index].orderIndex, 0);
    EnableWindow(combo_polyorder, default_strength_index == SG_STRENGTH_DETAIL_INDEX); // 詳細以外は自動設定なので無効化

    // Numeric Data ボタンを作成
    HWND button_numeric_data = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Numeric Data"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::NumericData,
        m_hInst,
        nullptr);
    SendMessage(button_numeric_data, WM_SETFONT, (WPARAM)hfont, TRUE);

    // Insert Object ボタンを作成
    HWND button_save = CreateWindowEx(
        0,
        WC_BUTTON,
        config->translate(config, L"Insert Object"),
        WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
        DIP(10), y_pos, DIP(300), item_height,
        m_hwnd,
        (HMENU)IDC_Button::InsertObject,
        m_hInst,
        nullptr);
    SendMessage(button_save, WM_SETFONT, (WPARAM)hfont, TRUE);
    // 開閉できる見出しを作成
    auto AddHeader = [&](IDC_Button id, int indent) {
        HWND h = CreateWindowEx(0, WC_BUTTON, L"", WS_VISIBLE | WS_CHILD | BS_OWNERDRAW,
            DIP(10 + indent), y_pos, DIP(300 - indent), item_height, m_hwnd, (HMENU)id, m_hInst, nullptr);
        SendMessage(h, WM_SETFONT, (WPARAM)hfont, TRUE);
        return h;
    };
    HWND header_analyze = AddHeader(IDC_Button::HeaderAnalyze, 0);
    HWND header_legacy  = AddHeader(IDC_Button::HeaderLegacy, 10);
    HWND header_insert  = AddHeader(IDC_Button::HeaderInsert, 0);
    HWND header_smooth  = AddHeader(IDC_Button::HeaderSmooth, 10);

    // 上から表示する順に登録
    m_rows = {
        { Section::None,    { button_file, button_info } },
        { Section::None,    { label_scale, trackbar_scale, hue_value_scale }, true },
        { Section::None,    { header_analyze }, true },
        { Section::Analyze, { label_range, combo_range } },
        { Section::Analyze, { button_range_set } },
        { Section::Analyze, { label_range_frames } },
        { Section::Analyze, { button_range_clear } },
        { Section::Analyze, { button_edit_result } },
        { Section::Analyze, { button2 } },
        { Section::Analyze, { header_legacy }, true },
        { Section::Legacy,  { label_track, combo_track } },
        { Section::Legacy,  { label_hue, trackbar_hue, hue_value_display } },
        { Section::Legacy,  { button_pre_track } },
        { Section::Legacy,  { button0 } },
        { Section::Legacy,  { button1 } },
        { Section::Legacy,  { button_view_result } },
        { Section::None,    { header_insert }, true },
        { Section::Insert,  { label_type, combo_type } },
        { Section::Insert,  { check_invert } },
        { Section::Insert,  { check_ignore_aspect } },
        { Section::Insert,  { check_smooth } },
        { Section::Insert,  { header_smooth }, true },
        { Section::Smooth,  { label_strength, combo_strength } },
        { Section::Smooth,  { label_window, combo_window } },
        { Section::Smooth,  { label_polyorder, combo_polyorder } },
        { Section::Insert,  { button_numeric_data } },
        { Section::Insert,  { button_save } },
    };
    Relayout();
}

// 親を含めて区画が開いているか
bool MainFrame::IsShown(Section section) const {
    switch (section) {
        case Section::Analyze: return m_openAnalyze;
        case Section::Legacy:  return m_openAnalyze && m_openLegacy;
        case Section::Insert:  return m_openInsert;
        case Section::Smooth:  return m_openInsert && m_openSmooth;
        default:               return true;
    }
}

// 見出しの区画を開閉
void MainFrame::ToggleSection(IDC_Button header) {
    bool& open = header == IDC_Button::HeaderAnalyze ? m_openAnalyze
               : header == IDC_Button::HeaderLegacy  ? m_openLegacy
               : header == IDC_Button::HeaderInsert  ? m_openInsert
               : m_openSmooth;
    open = !open;
    Relayout();
}

// 開いている区画だけを上から詰めて配置
void MainFrame::Relayout() {
    auto SetHeader = [this](IDC_Button id, const wchar_t* name, bool open) {
        std::wstring text = std::wstring(open ? L"▼ " : L"▶ ") + config->translate(config, name);
        SetWindowTextW(GetDlgItem(m_hwnd, (int)id), text.c_str());
    };
    SetHeader(IDC_Button::HeaderAnalyze, L"Analyze Settings", m_openAnalyze);
    SetHeader(IDC_Button::HeaderLegacy,  L"Legacy Flow",      m_openLegacy);
    SetHeader(IDC_Button::HeaderInsert,  L"Insert Settings",  m_openInsert);
    SetHeader(IDC_Button::HeaderSmooth,  L"Smooth Settings",  m_openSmooth);

    if (m_rows.empty()) return;

    // 全体の高さからスクロール範囲を更新
    int height = m_layoutTop * 2;
    for (const LayoutRow& row : m_rows) {
        if (IsShown(row.section)) height += m_rowStep + (row.header ? m_headerGap : 0);
    }
    RECT client;
    GetClientRect(m_hwnd, &client);
    m_scroll = std::clamp(m_scroll, 0, std::max(0, height - static_cast<int>(client.bottom)));
    SCROLLINFO si = { sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS };
    si.nMax  = height - 1;
    si.nPage = client.bottom;
    si.nPos  = m_scroll;
    SetScrollInfo(m_hwnd, SB_VERT, &si, TRUE);

    int y = m_layoutTop - m_scroll;
    for (const LayoutRow& row : m_rows) {
        bool shown = IsShown(row.section);
        if (shown && row.header) y += m_headerGap;
        for (HWND item : row.items) {
            RECT rc;
            GetWindowRect(item, &rc);
            MapWindowPoints(nullptr, m_hwnd, reinterpret_cast<POINT*>(&rc), 2);
            SetWindowPos(item, nullptr, rc.left, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(item, shown ? SW_SHOWNA : SW_HIDE);
        }
        if (shown) y += m_rowStep;
    }
    RedrawWindow(m_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// 指定位置までスクロール
void MainFrame::ScrollTo(int pos) {
    int before = m_scroll;
    m_scroll = pos;
    Relayout();
    if (m_scroll != before) UpdateWindow(m_hwnd);
}

// スクロールバーの操作
void MainFrame::OnScrollBar(int code) {
    SCROLLINFO si = { sizeof(si), SIF_ALL };
    GetScrollInfo(m_hwnd, SB_VERT, &si);
    switch (code) {
        case SB_LINEUP:        ScrollTo(m_scroll - m_rowStep); break;
        case SB_LINEDOWN:      ScrollTo(m_scroll + m_rowStep); break;
        case SB_PAGEUP:        ScrollTo(m_scroll - static_cast<int>(si.nPage)); break;
        case SB_PAGEDOWN:      ScrollTo(m_scroll + static_cast<int>(si.nPage)); break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: ScrollTo(si.nTrackPos); break;
        case SB_TOP:           ScrollTo(si.nMin); break;
        case SB_BOTTOM:        ScrollTo(si.nMax); break;
    }
}
