#pragma once

#define NOMINMAX

#include <windows.h>
#include "constants.hpp"
#include <commctrl.h>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "aviutl2_sdk/plugin2.h"
#include "aviutl2_sdk/logger2.h"
#include "aviutl2_sdk/config2.h"
//#include "TrackedData.hpp"
#include "config.h"
#include "tracker/tracker.hpp"
#include "insert/insert_object.hpp"
#include "ownerdraw.hpp"


enum class IDC_Button : int {
    SelectObject = 1001,
    Analyze,
    ClearResult,
    InsertObject,
    TrackingMethodCombo,
    HueTrackbar,
    ScaleTrackbar,
    HueValue,
    WndScale,
    ViewResult,
    InsertTypeCombo,
    InvertPosition,
    IgnoreAspectRatio,
    SmoothEnable,
    SgStrengthCombo,
    SgWindowCombo,
    SgOrderCombo,
    NumericData,
    Pretrack,
    EditResult,
    RangeCombo,
    RangeSet,
    RangeFrames,
    RangeClear,
    HeaderAnalyze,
    HeaderLegacy,
    HeaderInsert,
    HeaderSmooth
};

// 開閉できる区画
enum class Section { None, Analyze, Legacy, Insert, Smooth };

// 画面の1行分
struct LayoutRow {
    Section           section;
    std::vector<HWND> items;
    bool              header = false;
};

// SGフィルタの強さ
struct SGStrengthPreset { int windowIndex; int orderIndex; };
extern const wchar_t* sg_strength_options[];
extern const int SG_STRENGTH_N;
extern const int SG_STRENGTH_DETAIL_INDEX;
extern const SGStrengthPreset sg_strength_presets[];

extern HINSTANCE    hModuleDLL;
extern EDIT_HANDLE* edit_handle; // main.cpp で定義。グローバルように参照。後で消す。

struct HOST_APP_TABLE;

class MainFrame {
public:
    MainFrame(HINSTANCE hInst, HOST_APP_TABLE* host, EDIT_HANDLE* edit_handle);
    HWND      hwnd()  const { return m_hwnd; }
    HINSTANCE hInst() const { return m_hInst; }
    int       hueValue() const { return m_hueValue; }

private:
    // this を渡したらクラッシュするため

    // lpfnWndProc に渡せる関数は4引数固定
    // 非 static メンバ関数はコンパイラが this を第1引数に追加するため形が合わない
    // -> static にして this を消す
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    void CreateControls();
    void Relayout();
    void ScrollTo(int pos);
    void OnScrollBar(int code);
    void ToggleSection(IDC_Button header);
    bool IsShown(Section section) const;

    void OnSelectObject();
    void OnAnalyze();
    void OnInsertObject();
    void OnClearResult();
    void OnCheckboxClick(HWND hBtn);

    HWND            m_hwnd       = nullptr;
    HINSTANCE       m_hInst      = nullptr;
    HOST_APP_TABLE* m_host       = nullptr;
    EDIT_HANDLE*    m_edit_handle = nullptr;
    LOG_HANDLE*     m_logger     = nullptr;
    CONFIG_HANDLE*  m_config     = nullptr;
    std::string     m_modelDir;
    int             m_hueValue   = 180;
    // imshow ウィンドウのリサイズ倍率
    // 1.01以上で無効とする
    double          m_wndScale   = 1.01;

    // Tracker インスタンス
    Tracker m_tracker;

    // システムカラー
    SystemColors m_colors;

    // 状態管理
    std::vector<LayoutRow> m_rows;
    int  m_layoutTop   = 0;
    int  m_rowStep     = 0;
    int  m_headerGap   = 0;
    int  m_scroll      = 0;
    bool m_openAnalyze = true;
    bool m_openLegacy  = false;
    bool m_openInsert  = true;
    bool m_openSmooth  = false;
};
