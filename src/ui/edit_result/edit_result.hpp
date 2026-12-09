#pragma once
#include <windows.h>
#include <vector>
#include <opencv2/core.hpp>
#include "tracker/tracker.hpp"
#include "constants.hpp"

class ResultList;

// コピーした1行分の結果
struct ClipRow {
    int        offset; // 先頭行からの位置
    cv::Rect2d rect;
    bool       found;
};

// 元に戻す用の結果の記録
struct Snapshot {
    std::vector<cv::Rect2d> results;
    std::vector<bool>       found;
};

// 再生モード
enum class PlayMode {
    Once,   // -> 端まで行ったら停止
    Bounce, // <-> 端で折り返す
    Loop,   // loop 順方向は右端から左端へジャンプ。逆方向は左端で順方向に切り替える
};

// 閉じた時の配置
struct EditLayout {
    bool valid        = false;
    SIZE calc         = {};    // Wnd Scale からの計算サイズ
    RECT edit         = {};
    RECT list         = {};
    RECT pretrack     = {};
    bool listOpen     = false;
    bool pretrackOpen = false;
};

class EditResult {
public:
    static EditResult* Create(HWND parent, Tracker* tracker, HINSTANCE hInst, EDIT_HANDLE* edit_handle, int hueValue, double wndScale, int method);

private:
    HWND         m_hwnd        = nullptr;
    HWND         m_parent      = nullptr; // 呼び出し元ウィンドウ
    HWND         m_trackbar    = nullptr;
    HWND         m_frameLabel  = nullptr; // 現在のフレーム番号
    HWND         m_startLabel  = nullptr; // 解析開始フレーム
    HWND         m_endLabel    = nullptr; // 解析終了フレーム
    HWND         m_speedLabel  = nullptr;
    HWND         m_speedEdit   = nullptr; // 再生速度の倍率
    HWND         m_speedX      = nullptr;
    HWND         m_methodLabel = nullptr;
    HWND         m_methodCombo = nullptr; // トラッキング手法
    HWND         m_listBtn     = nullptr; // Result List の表示
    HWND         m_pretrackWnd = nullptr; // 開いている Pre-track
    SIZE         m_calc        = {};      // Wnd Scale からの計算サイズ
    HWND         m_pretrackBtn = nullptr; // Pre-track 設定
    HWND         m_previewChk  = nullptr; // Pre-track の表示切替
    HINSTANCE    m_hInst       = nullptr;
    bool         m_reloadPending = false; // 再描画の予約中
    HWND         m_hueLabel      = nullptr;
    HWND         m_hueBar        = nullptr; // 成功色
    HWND         m_hueText       = nullptr;
    HWND         m_trackLabel  = nullptr; // "Track"
    HWND         m_buttons[17] = {};      // 再生・コマ送り・Track のボタン
    HFONT        m_font        = nullptr;
    HFONT        m_labelFont   = nullptr;
    Tracker*     m_tracker     = nullptr;
    EDIT_HANDLE* m_edit_handle = nullptr;
    ResultList*  m_list        = nullptr; // 結果一覧ウィンドウ
    int          m_hueValue    = 180;
    UINT         m_dpi         = 96;
    int          m_pos         = 0;       // 表示中のフレーム位置
    int          m_markIn      = 0;       // 解析開始位置
    int          m_markOut     = 0;       // 解析終了位置
    cv::Mat      m_frame;                 // 表示中の画像 (BGRA)

    int          m_playDir     = 0;       // 現在の再生方向 (1: 順方向, -1: 逆方向, 0: 停止)
    int          m_playOrigin  = 0;       // 再生を開始したボタンの方向。折り返しても変化なし
    int          m_trackDir    = 0;       // 解析中の方向 (1: 右, -1: 左, 0: 停止)
    PlayMode     m_mode        = PlayMode::Once;
    double       m_fps         = 30.0;    // プロジェクトのフレームレート
    double       m_speed       = 1.0;     // 再生速度の倍率

    // マウス操作
    enum Hit { HIT_TL, HIT_TR, HIT_BR, HIT_BL, HIT_LEFT, HIT_RIGHT, HIT_TOP, HIT_BOTTOM, HIT_INSIDE, HIT_EMPTY, HIT_NONE };
    enum class Drag { None, Corner, EdgeX, EdgeY, Move };
    Drag         m_drag   = Drag::None;
    cv::Point2d  m_anchor;                // Corner: 固定する対角。Move: つかんだ位置の差
    std::vector<cv::Rect2d> m_savedResults; // ドラッグ前の結果
    std::vector<bool>       m_savedFound;   // ドラッグ前の判定
    std::vector<ClipRow>    m_clip;         // コピーした行
    std::vector<Snapshot>   m_undo;         // 元に戻す履歴
    std::vector<Snapshot>   m_redo;         // やり直しの履歴

    // 画像の表示領域 (x, y, w, h) と、画像座標 -> 画面座標の倍率
    // top: 表示領域のウィンドウ内での上端
    struct View { int area_w = 0, area_h = 0, top = 0, x = 0, y = 0, w = 0, h = 0; double scale = 1.0; };

    View GetView() const;
    void ShowFrame(int pos);
    void OnHueChanged();
    void LoadFrame();
    void Paint(HDC hdc);
    void DrawFrame(HDC hdc, const View& v);
    void DrawResult(HDC hdc, const View& v);
    RECT ToView(const cv::Rect2d& r, const View& v, int yoff) const;
    cv::Point2d ToImage(POINT p, const View& v) const;
    Hit  HitTest(POINT p) const;
    void OnMouseDown(POINT p);
    void OnMouseMove(POINT p);
    void CancelDrag();
    void EndDrag();
    void PushUndo();
    void Undo();
    void Redo();

    int  TopHeight() const;
    int  TrackbarHeight() const;
    int  ButtonRowHeight() const;
    int  BottomHeight() const;
    int  LabelWidth() const;
    int  LastPos() const;
    int  TimerInterval() const;

    void Goto(int pos);
    void SetMarks(int in, int out);
    void StartPlay(int dir);
    void StopPlay();
    void StepPlay();
    void UpdateButtons();
    void EnableButtons();
    void StartTrack(int dir);
    void StopTrack();
    void TrackStep(int dir);
    bool CanTrack(int dir) const;
    bool PrepareTrack(int dir);
    bool AdvanceTrack(int dir);
    void OnTrackTimer();
    void JumpToEdge(int dir);
    void OnButton(int index);
    bool OnKey(WPARAM key);
    bool OnChar(wchar_t ch, bool repeat);
    void MoveBox(int dx, int dy);
    void RunRowCommand(RowCommand command, const std::vector<int>& rows);
    void CopyRows(const std::vector<int>& rows);
    void PasteRows(const std::vector<int>& rows);
    void OnSpeedChanged();
    void OpenList(const RECT* rect = nullptr);
    void OpenPreTrack(const POINT* pos = nullptr);
    void SaveLayout();

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
    static EditLayout s_layout;
};
