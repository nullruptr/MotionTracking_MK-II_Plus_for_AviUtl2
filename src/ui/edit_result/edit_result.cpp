#include "edit_result.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include "ui/result_list/result_list.hpp"
#include "ui/pre_track/pre_track.hpp"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <string>
#include <opencv2/imgproc.hpp>

static constexpr wchar_t CLASS_NAME[] = L"MotionTracker_EditResult";
static constexpr UINT    TIMER_PLAY   = 1;
static constexpr UINT    TIMER_TRACK  = 2;
static constexpr UINT    TIMER_RELOAD = 3;
static constexpr size_t  UNDO_LIMIT   = 200;

// ボタンの並び
enum Btn : int {
    BTN_MARK_IN, BTN_IN_MINUS, BTN_OUT_MINUS, BTN_MARK_OUT, BTN_TO_START, BTN_PREV_EDGE, BTN_PLAY_BACK, BTN_STEP_BACK, BTN_STEP_FWD,
    BTN_PLAY_FWD, BTN_NEXT_EDGE, BTN_TO_END, BTN_MODE,
    BTN_TRACK_LEFT, BTN_TRACK_LEFT1, BTN_TRACK_RIGHT1, BTN_TRACK_RIGHT, BTN_COUNT
};
static constexpr int ID_BTN_FIRST = 300;
static constexpr int ID_SPEED     = 320;
static constexpr int ID_METHOD    = 321;
static constexpr int ID_PRETRACK  = 322;
static constexpr int ID_PREVIEW   = 323;
static constexpr int ID_RESULTLIST = 324;

static const wchar_t* BTN_TEXT[BTN_COUNT] = {
    L"[", L"[-", L"]-", L"]", L"|◀◀", L"|◀T", L"◀", L"◀|", L"|▶", L"▶", L"T▶|", L"▶▶|", L"->",
    L"◀T", L"◀T|", L"|T▶", L"T▶"
};

bool EditResult::s_registered = false;
EditLayout EditResult::s_layout;

int EditResult::TopHeight() const {
    return utils::FromDIP(60, m_dpi);
}

int EditResult::TrackbarHeight() const {
    return utils::FromDIP(32, m_dpi);
}

int EditResult::ButtonRowHeight() const {
    return utils::FromDIP(36, m_dpi);
}

// スライダーとボタンの合計の高さ
int EditResult::BottomHeight() const {
    return TrackbarHeight() + ButtonRowHeight();
}

int EditResult::LabelWidth() const {
    return utils::FromDIP(52, m_dpi);
}

// 選択範囲か、解析済みの数の多い方
int EditResult::LastPos() const {
    int analyzed = static_cast<int>(m_tracker->Results().size());
    int range    = m_tracker->RangeEnd() - m_tracker->RangeStart() + 1;
    return std::max(0, std::max(analyzed, range) - 1);
}

// 再生のタイマー間隔。FPS と倍率から計算
int EditResult::TimerInterval() const {
    return std::max(1, static_cast<int>(1000.0 / (m_fps * m_speed)));
}

// 表示中のフレーム画像を読み込み
void EditResult::LoadFrame() {
    int frame = m_tracker->RangeStart() + m_pos;
    const PreTrackSettings& s = m_tracker->PreTrackParams();
    bool preview = SendMessage(m_previewChk, BM_GETCHECK, 0, 0) == BST_CHECKED;

    cv::Mat img;
    if (preview && (s.bgs_enable || s.hsv_enable)) {
        // 例外は WndProc の外へ出さない
        try {
            cv::Mat bgr = pretrack_apply(s, m_edit_handle, m_tracker->RangeStart(), m_tracker->RangeEnd(), frame);
            if (!bgr.empty()) cv::cvtColor(bgr, img, cv::COLOR_BGR2BGRA);
        } catch (const cv::Exception&) {
            img.release();
        }
    }
    if (img.empty()) {
        m_edit_handle->rendering_scene_video(frame, &img,
            [](void* param, int, const void* buffer, int w, int h, int pitch) {
                cv::Mat rgba(h, w, CV_8UC4, const_cast<void*>(buffer), static_cast<size_t>(pitch));
                cv::cvtColor(rgba, *static_cast<cv::Mat*>(param), cv::COLOR_RGBA2BGRA);
            });
        m_edit_handle->wait_rendering_task();
    }

    if (!img.empty()) m_frame = img;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// 指定位置のフレーム画像を取得
void EditResult::ShowFrame(int pos) {
    m_pos = pos;
    int frame = m_tracker->RangeStart() + pos;

    LoadFrame();
    SetWindowTextW(m_frameLabel, std::to_wstring(frame).c_str());
    if (m_list) m_list->SetCurrent(pos);
    EnableButtons();
}

// 解析区間の設定と表示更新
void EditResult::SetMarks(int in, int out) {
    m_markIn  = in;
    m_markOut = std::max(in, out);
    m_tracker->SetMarks(m_markIn, m_markOut);
    SetWindowTextW(m_startLabel, std::to_wstring(m_tracker->RangeStart() + m_markIn).c_str());
    SetWindowTextW(m_endLabel, std::to_wstring(m_tracker->RangeStart() + m_markOut).c_str());
    if (m_list) m_list->SetMarks(m_markIn, m_markOut);
    EnableButtons();
}

// スライダーを動かして、フレームを表示
void EditResult::Goto(int pos) {
    pos = std::clamp(pos, 0, LastPos());
    SendMessage(m_trackbar, TBM_SETPOS, TRUE, pos);
    ShowFrame(pos);
}

void EditResult::UpdateButtons() {
    SetWindowTextW(m_buttons[BTN_PLAY_BACK], m_playOrigin < 0 ? L"■" : BTN_TEXT[BTN_PLAY_BACK]);
    SetWindowTextW(m_buttons[BTN_PLAY_FWD],  m_playOrigin > 0 ? L"■" : BTN_TEXT[BTN_PLAY_FWD]);
    SetWindowTextW(m_buttons[BTN_TRACK_LEFT],  m_trackDir < 0 ? L"■" : BTN_TEXT[BTN_TRACK_LEFT]);
    SetWindowTextW(m_buttons[BTN_TRACK_RIGHT], m_trackDir > 0 ? L"■" : BTN_TEXT[BTN_TRACK_RIGHT]);
    EnableButtons();
}

// ボタンの有効状態を更新
void EditResult::EnableButtons() {
    int active = -1;
    if (m_playOrigin != 0) active = m_playOrigin < 0 ? BTN_PLAY_BACK : BTN_PLAY_FWD;
    else if (m_trackDir != 0) active = m_trackDir < 0 ? BTN_TRACK_LEFT : BTN_TRACK_RIGHT;

    for (int i = 0; i < BTN_COUNT; i++) {
        bool enable = active < 0 || i == active || (m_playOrigin != 0 && i == BTN_MODE);
        // 区間外は解析不可
        bool outside = m_pos < m_markIn || m_pos > m_markOut;
        if (outside && i >= BTN_TRACK_LEFT && i <= BTN_TRACK_RIGHT && i != active) enable = false;
        EnableWindow(m_buttons[i], enable);
    }
}

// 移動先が解析区間内か判定
bool EditResult::CanTrack(int dir) const {
    int next = m_pos + dir;
    return next >= m_markIn && next <= m_markOut;
}

// 現在の四角で追跡を準備
bool EditResult::PrepareTrack(int dir) {
    if (!CanTrack(dir)) return false;
    if (!m_tracker->IsAnalyzed(m_pos) || !m_tracker->Found()[m_pos]) {
        MessageBoxW(m_hwnd, L"No tracking box on this frame.", L"Operation Error", MB_OK | MB_ICONWARNING);
        return false;
    }
    int method = static_cast<int>(SendMessage(m_methodCombo, CB_GETCURSEL, 0, 0));
    return m_tracker->BeginTrack(m_edit_handle, static_cast<TrackingMethod>(method), m_pos);
}

// 隣のフレームを追跡して移動
bool EditResult::AdvanceTrack(int dir) {
    int next = m_pos + dir;
    bool found = m_tracker->TrackTo(m_edit_handle, next);
    Goto(next);
    return found;
}

// dir 方向へ区間の端まで解析
void EditResult::StartTrack(int dir) {
    if (!PrepareTrack(dir)) return;
    PushUndo();
    m_trackDir = dir;
    UpdateButtons();
    SetTimer(m_hwnd, TIMER_TRACK, USER_TIMER_MINIMUM, nullptr);
}

void EditResult::StopTrack() {
    if (m_trackDir == 0) return;
    m_trackDir = 0;
    KillTimer(m_hwnd, TIMER_TRACK);
    m_tracker->EndTrack();
    UpdateButtons();
}

// 解析中の1フレーム分の処理
void EditResult::OnTrackTimer() {
    if (m_trackDir == 0) return;
    // 失敗か区間の端で停止
    if (!CanTrack(m_trackDir) || !AdvanceTrack(m_trackDir) || !CanTrack(m_trackDir)) StopTrack();
}

// 1フレーム分だけ dir 方向へ解析
void EditResult::TrackStep(int dir) {
    if (!PrepareTrack(dir)) return;
    PushUndo();
    AdvanceTrack(dir);
    m_tracker->EndTrack();
}

void EditResult::StartPlay(int dir) {
    m_playDir    = dir;
    m_playOrigin = dir;
    SetTimer(m_hwnd, TIMER_PLAY, TimerInterval(), nullptr);
    UpdateButtons();
}

void EditResult::StopPlay() {
    if (m_playDir == 0) return;
    m_playDir    = 0;
    m_playOrigin = 0;
    KillTimer(m_hwnd, TIMER_PLAY);
    UpdateButtons();
}

// 再生中の1フレーム分の処理
void EditResult::StepPlay() {
    int next = m_pos + m_playDir;
    if (next < 0 || next > LastPos()) {
        if (LastPos() == 0) {
            StopPlay();
            return;
        }
        switch (m_mode) {
        case PlayMode::Once:
            StopPlay();
            return;
        case PlayMode::Bounce:
            // 端で折り返す
            m_playDir = -m_playDir;
            next = m_pos + m_playDir;
            break;
        case PlayMode::Loop:
            if (m_playDir > 0) {
                // 右端から左端へジャンプ
                next = 0;
            } else {
                // 逆再生で左端まで行ったら、順方向に切り替える
                m_playDir = 1;
                next = m_pos + 1;
            }
            break;
        }
    }
    Goto(next);
}

// 結果がある区間の端へ移動
void EditResult::JumpToEdge(int dir) {
    int n = static_cast<int>(m_tracker->Results().size());
    auto isEdge = [&](int i) {
        if (!m_tracker->IsAnalyzed(i)) return false;
        return !m_tracker->IsAnalyzed(i - 1) || !m_tracker->IsAnalyzed(i + 1);
    };
    for (int i = m_pos + dir; i >= 0 && i <= LastPos(); i += dir) {
        if (i < n && isEdge(i)) {
            Goto(i);
            return;
        }
    }
    Goto(dir < 0 ? 0 : LastPos());
}

void EditResult::OnButton(int index) {
    // 再生・モード以外のボタンは、再生を止める
    if (index != BTN_PLAY_BACK && index != BTN_PLAY_FWD && index != BTN_MODE) StopPlay();

    switch (index) {
    case BTN_MARK_IN:   SetMarks(m_pos, m_markOut); break;
    case BTN_IN_MINUS:  SetMarks(0, m_markOut); break;
    case BTN_OUT_MINUS: SetMarks(m_markIn, LastPos()); break;
    case BTN_MARK_OUT:  SetMarks(m_markIn, m_pos); break;
    case BTN_TO_START:  Goto(m_markIn); break;
    case BTN_PREV_EDGE: JumpToEdge(-1); break;
    case BTN_PLAY_BACK: if (m_playOrigin == -1) StopPlay(); else StartPlay(-1); break;
    case BTN_STEP_BACK: Goto(m_pos - 1); break;
    case BTN_STEP_FWD:  Goto(m_pos + 1); break;
    case BTN_PLAY_FWD:  if (m_playOrigin == 1) StopPlay(); else StartPlay(1); break;
    case BTN_NEXT_EDGE: JumpToEdge(1); break;
    case BTN_TO_END:    Goto(m_markOut); break;
    case BTN_MODE: {
        // -> / <-> / loop の順に切り替え
        static const wchar_t* text[] = { L"->", L"<->", L"Loop" };
        m_mode = static_cast<PlayMode>((static_cast<int>(m_mode) + 1) % 3);
        SetWindowTextW(m_buttons[BTN_MODE], text[static_cast<int>(m_mode)]);
        break;
    }
    case BTN_TRACK_LEFT:   if (m_trackDir == -1) StopTrack(); else StartTrack(-1); break;
    case BTN_TRACK_LEFT1:  TrackStep(-1); break;
    case BTN_TRACK_RIGHT1: TrackStep(1); break;
    case BTN_TRACK_RIGHT:  if (m_trackDir == 1) StopTrack(); else StartTrack(1); break;
    }
}

// 履歴に積む
void EditResult::PushUndo() {
    m_undo.push_back({ m_tracker->Results(), m_tracker->Found() });
    if (m_undo.size() > UNDO_LIMIT) m_undo.erase(m_undo.begin());
    m_redo.clear();
}

// 元に戻す
void EditResult::Undo() {
    if (m_undo.empty() || m_playDir != 0 || m_trackDir != 0 || m_drag != Drag::None) return;
    m_redo.push_back({ m_tracker->Results(), m_tracker->Found() });
    m_tracker->RestoreResults(std::move(m_undo.back().results), std::move(m_undo.back().found));
    m_undo.pop_back();
    if (m_list) m_list->RefreshAll();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// やり直し
void EditResult::Redo() {
    if (m_redo.empty() || m_playDir != 0 || m_trackDir != 0 || m_drag != Drag::None) return;
    m_undo.push_back({ m_tracker->Results(), m_tracker->Found() });
    m_tracker->RestoreResults(std::move(m_redo.back().results), std::move(m_redo.back().found));
    m_redo.pop_back();
    if (m_list) m_list->RefreshAll();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// 表示中の四角を移動
void EditResult::MoveBox(int dx, int dy) {
    if (m_playDir != 0 || m_trackDir != 0 || m_drag != Drag::None || m_frame.empty()) return;
    if (!m_tracker->IsAnalyzed(m_pos)) return;
    PushUndo();
    cv::Rect2d r = m_tracker->Results()[m_pos];
    if (dx != 0) r.x = std::clamp(r.x + dx, 0.0, std::max(0.0, m_frame.cols - r.width));
    if (dy != 0) r.y = std::clamp(r.y + dy, 0.0, std::max(0.0, m_frame.rows - r.height));
    m_tracker->SetResult(m_pos, r);
    if (m_list) m_list->Refresh();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// 選択行をコピー
void EditResult::CopyRows(const std::vector<int>& rows) {
    m_clip.clear();
    for (int row : rows) {
        ClipRow c{ row - rows.front(), {}, false };
        if (m_tracker->IsAnalyzed(row)) {
            c.rect  = m_tracker->Results()[row];
            c.found = m_tracker->Found()[row];
        }
        m_clip.push_back(c);
    }
    if (m_list) m_list->SetCanPaste(!m_clip.empty());
}

// 先頭の選択行から貼り付け
void EditResult::PasteRows(const std::vector<int>& rows) {
    if (m_clip.empty()) return;
    // 1行のコピーは選択行すべてへ
    if (m_clip.size() == 1) {
        for (int row : rows) m_tracker->PutResult(row, m_clip[0].rect, m_clip[0].found);
        return;
    }
    for (const ClipRow& c : m_clip) {
        int pos = rows.front() + c.offset;
        if (pos <= LastPos()) m_tracker->PutResult(pos, c.rect, c.found);
    }
}

// 指定行の編集操作
void EditResult::RunRowCommand(RowCommand command, const std::vector<int>& rows) {
    if (m_trackDir != 0 || m_drag != Drag::None || rows.empty()) return;
    StopPlay();
    if (command == RowCommand::Cut || command == RowCommand::Delete || command == RowCommand::Paste) PushUndo();
    // 複数選択は先頭を開始点、末尾を終了点
    if (command == RowCommand::SetIn)  SetMarks(rows.front(), m_markOut);
    if (command == RowCommand::SetOut) SetMarks(m_markIn, rows.back());
    if (command == RowCommand::Cut || command == RowCommand::Copy) CopyRows(rows);
    if (command == RowCommand::Cut || command == RowCommand::Delete) {
        for (int row : rows) m_tracker->EraseResult(row);
    }
    if (command == RowCommand::Paste) PasteRows(rows);
    if (m_list) m_list->RefreshAll();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// キー操作の処理
bool EditResult::OnKey(WPARAM key) {
    // ドラッグ中は取り消しのみ受付
    if (m_drag != Drag::None) {
        if (key == VK_ESCAPE) CancelDrag();
        return true;
    }
    if (key == VK_DELETE) {
        RunRowCommand(RowCommand::Delete, { m_pos });
        return true;
    }
    if (key == 'Z' && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) {
        if (GetKeyState(VK_SHIFT) < 0) Redo();
        else Undo();
        return true;
    }
    if (GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && (key == 'X' || key == 'C' || key == 'V')) {
        RowCommand command = key == 'X' ? RowCommand::Cut : key == 'C' ? RowCommand::Copy : RowCommand::Paste;
        RunRowCommand(command, { m_pos });
        return true;
    }
    // 再生と停止の切り替え
    if (key == VK_SPACE && GetKeyState(VK_MENU) >= 0) {
        if (m_playDir != 0) StopPlay();
        else if (IsWindowEnabled(m_buttons[BTN_PLAY_FWD])) OnButton(BTN_PLAY_FWD);
        return true;
    }
    if (key != VK_LEFT && key != VK_RIGHT && key != VK_UP && key != VK_DOWN) return false;
    bool shift = GetKeyState(VK_SHIFT) < 0;
    bool ctrl  = GetKeyState(VK_CONTROL) < 0;
    bool alt   = GetKeyState(VK_MENU) < 0;
    // 無効なボタンは実行しない
    auto Press = [this](int index) {
        if (IsWindowEnabled(m_buttons[index])) OnButton(index);
    };
    if (alt) {
        if (key == VK_LEFT)  Press(BTN_PREV_EDGE);
        if (key == VK_RIGHT) Press(BTN_NEXT_EDGE);
        if (key == VK_UP)    Press(BTN_MARK_OUT);
        if (key == VK_DOWN)  Press(BTN_MARK_IN);
    } else if (ctrl) {
        if (key == VK_LEFT)  Press(BTN_STEP_BACK);
        if (key == VK_RIGHT) Press(BTN_STEP_FWD);
    } else {
        int step = shift ? 10 : 1;
        int dx = key == VK_LEFT ? -step : key == VK_RIGHT ? step : 0;
        int dy = key == VK_UP ? -step : key == VK_DOWN ? step : 0;
        MoveBox(dx, dy);
    }
    return true;
}

// 解析キーの処理
bool EditResult::OnChar(wchar_t ch, bool repeat) {
    if (m_drag != Drag::None) return true;
    int index = -1;
    switch (ch) {
    case L'<': index = BTN_TRACK_LEFT; break;
    case L':': index = BTN_TRACK_LEFT1; break;
    case L';': index = BTN_TRACK_RIGHT1; break;
    case L'>': index = BTN_TRACK_RIGHT; break;
    default: return false;
    }
    // 連続解析は長押しを無視
    if (repeat && (index == BTN_TRACK_LEFT || index == BTN_TRACK_RIGHT)) return true;
    if (IsWindowEnabled(m_buttons[index])) OnButton(index);
    return true;
}

// 結果一覧を開く
void EditResult::OpenList(const RECT* rect) {
    if (m_list) return;
    m_list = ResultList::Create(m_hwnd, m_tracker, m_hInst, rect);
    if (!m_list) return;
    EnableWindow(m_listBtn, FALSE);
    m_list->SetMarks(m_markIn, m_markOut);
    m_list->SetCanPaste(!m_clip.empty());
    m_list->SetCurrent(m_pos);
    SetFocus(m_hwnd);
}

// Pre-track を開く
void EditResult::OpenPreTrack(const POINT* pos) {
    if (m_pretrackWnd) return;
    PreTrack* pt = PreTrack::Create(m_hwnd, m_tracker, m_hInst, m_edit_handle, 1.01, PreTrackMode::EditResult, pos);
    if (!pt) return;
    m_pretrackWnd = pt->Hwnd();
    EnableWindow(m_pretrackBtn, FALSE);
}

// 各ウィンドウの配置を保存
void EditResult::SaveLayout() {
    if (IsIconic(m_hwnd)) ShowWindow(m_hwnd, SW_RESTORE);
    EditLayout& l = s_layout;
    l = EditLayout{};
    l.valid = true;
    l.calc  = m_calc;
    GetWindowRect(m_hwnd, &l.edit);
    if (m_list) {
        l.listOpen = true;
        GetWindowRect(m_list->Hwnd(), &l.list);
    }
    if (m_pretrackWnd && IsWindow(m_pretrackWnd)) {
        l.pretrackOpen = true;
        GetWindowRect(m_pretrackWnd, &l.pretrack);
    }
}

// 再生速度の倍率
void EditResult::OnSpeedChanged() {
    wchar_t buf[32] = {};
    GetWindowTextW(m_speedEdit, buf, 32);
    wchar_t* end = nullptr;
    double v = wcstod(buf, &end);
    if (end == buf || v <= 0.0) return;
    m_speed = std::clamp(v, 0.05, 20.0);
    // 再生中なら、すぐ反映
    if (m_playDir != 0) SetTimer(m_hwnd, TIMER_PLAY, TimerInterval(), nullptr);
}

// 画像の表示領域。縦横比を保って、画像領域に収める
EditResult::View EditResult::GetView() const {
    View v;
    RECT client;
    GetClientRect(m_hwnd, &client);
    v.top    = TopHeight();
    v.area_w = client.right;
    v.area_h = client.bottom - v.top - BottomHeight();
    if (m_frame.empty() || v.area_w <= 0 || v.area_h <= 0) return v;

    v.scale = std::min(static_cast<double>(v.area_w) / m_frame.cols,
                       static_cast<double>(v.area_h) / m_frame.rows);
    v.w = static_cast<int>(m_frame.cols * v.scale);
    v.h = static_cast<int>(m_frame.rows * v.scale);
    v.x = (v.area_w - v.w) / 2;
    v.y = (v.area_h - v.h) / 2;
    return v;
}

// rendering_scene_video で取得した画像
void EditResult::DrawFrame(HDC hdc, const View& v) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize        = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth       = m_frame.cols;
    bi.bmiHeader.biHeight      = -m_frame.rows; // 上から下
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(hdc, HALFTONE);
    SetBrushOrgEx(hdc, 0, 0, nullptr);
    StretchDIBits(hdc, v.x, v.y, v.w, v.h, 0, 0, m_frame.cols, m_frame.rows,
                  m_frame.data, &bi, DIB_RGB_COLORS, SRCCOPY);
}

// 画像座標の四角を、画面座標にする
RECT EditResult::ToView(const cv::Rect2d& r, const View& v, int yoff) const {
    RECT out;
    out.left   = v.x + static_cast<int>(r.x * v.scale);
    out.top    = yoff + v.y + static_cast<int>(r.y * v.scale);
    out.right  = v.x + static_cast<int>((r.x + r.width) * v.scale);
    out.bottom = yoff + v.y + static_cast<int>((r.y + r.height) * v.scale);
    return out;
}

// 画面座標を、画像座標にする
cv::Point2d EditResult::ToImage(POINT p, const View& v) const {
    double x = (p.x - v.x) / v.scale;
    double y = (p.y - v.top - v.y) / v.scale;
    return { std::clamp(x, 0.0, static_cast<double>(m_frame.cols)),
             std::clamp(y, 0.0, static_cast<double>(m_frame.rows)) };
}

// つまむ場所の判定
EditResult::Hit EditResult::HitTest(POINT p) const {
    if (m_frame.empty()) return HIT_NONE;
    View v = GetView();
    RECT img = { v.x, v.top + v.y, v.x + v.w, v.top + v.y + v.h };

    // 四角がないフレームは、画像上のどこでも描ける
    if (!m_tracker->IsAnalyzed(m_pos)) {
        return PtInRect(&img, p) ? HIT_EMPTY : HIT_NONE;
    }

    RECT r = ToView(m_tracker->Results()[m_pos], v, v.top);
    int rad = utils::FromDIP(8, m_dpi);
    POINT corners[4] = { { r.left, r.top }, { r.right, r.top }, { r.right, r.bottom }, { r.left, r.bottom } };
    for (int i = 0; i < 4; i++) {
        if (std::abs(p.x - corners[i].x) <= rad && std::abs(p.y - corners[i].y) <= rad) return static_cast<Hit>(i);
    }
    // 辺の判定
    int er = utils::FromDIP(5, m_dpi);
    if (p.y >= r.top && p.y <= r.bottom) {
        if (std::abs(p.x - r.left) <= er) return HIT_LEFT;
        if (std::abs(p.x - r.right) <= er) return HIT_RIGHT;
    }
    if (p.x >= r.left && p.x <= r.right) {
        if (std::abs(p.y - r.top) <= er) return HIT_TOP;
        if (std::abs(p.y - r.bottom) <= er) return HIT_BOTTOM;
    }
    if (PtInRect(&r, p)) return HIT_INSIDE;
    return PtInRect(&img, p) ? HIT_EMPTY : HIT_NONE;
}

void EditResult::OnMouseDown(POINT p) {
    if (m_playDir != 0 || m_trackDir != 0) return;
    Hit h = HitTest(p);
    if (h == HIT_NONE) return;

    View v = GetView();
    cv::Point2d ip = ToImage(p, v);
    cv::Rect2d r;
    if (h != HIT_EMPTY) r = m_tracker->Results()[m_pos];
    // 取り消し用に保存
    m_savedResults = m_tracker->Results();
    m_savedFound   = m_tracker->Found();
    PushUndo();
    if (h == HIT_INSIDE) {
        m_drag   = Drag::Move;
        m_anchor = ip - r.tl();
    } else if (h == HIT_EMPTY) {
        m_drag   = Drag::Corner;
        m_anchor = ip;
    } else if (h == HIT_LEFT || h == HIT_RIGHT) {
        // 対辺を固定
        m_drag     = Drag::EdgeX;
        m_anchor.x = h == HIT_LEFT ? r.x + r.width : r.x;
    } else if (h == HIT_TOP || h == HIT_BOTTOM) {
        m_drag     = Drag::EdgeY;
        m_anchor.y = h == HIT_TOP ? r.y + r.height : r.y;
    } else {
        // つまんだ角の対角を固定
        cv::Point2d c[4] = { r.tl(), { r.x + r.width, r.y }, r.br(), { r.x, r.y + r.height } };
        m_drag   = Drag::Corner;
        m_anchor = c[(h + 2) % 4];
    }
    SetCapture(m_hwnd);
}

// ドラッグを破棄して元に戻す
void EditResult::CancelDrag() {
    if (m_drag == Drag::None) return;
    m_drag = Drag::None;
    ReleaseCapture();
    if (!m_undo.empty()) m_undo.pop_back();
    m_tracker->RestoreResults(m_savedResults, m_savedFound);
    if (m_list) m_list->RefreshAll();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// ドラッグ終了
void EditResult::EndDrag() {
    if (m_drag == Drag::None) return;
    m_drag = Drag::None;
    ReleaseCapture();
    if (!m_undo.empty() && m_tracker->Results() == m_savedResults && m_tracker->Found() == m_savedFound) m_undo.pop_back();
}

void EditResult::OnMouseMove(POINT p) {
    if (m_drag == Drag::None) return;
    View v = GetView();
    cv::Point2d ip = ToImage(p, v);
    cv::Rect2d r;

    if (m_drag == Drag::Corner) {
        r = cv::Rect2d(std::min(m_anchor.x, ip.x), std::min(m_anchor.y, ip.y),
                       std::abs(ip.x - m_anchor.x), std::abs(ip.y - m_anchor.y));
        if (r.width < 1 || r.height < 1) return;
    } else if (m_drag == Drag::EdgeX) {
        r = m_tracker->Results()[m_pos];
        r.x     = std::min(m_anchor.x, ip.x);
        r.width = std::abs(ip.x - m_anchor.x);
        if (r.width < 1) return;
    } else if (m_drag == Drag::EdgeY) {
        r = m_tracker->Results()[m_pos];
        r.y      = std::min(m_anchor.y, ip.y);
        r.height = std::abs(ip.y - m_anchor.y);
        if (r.height < 1) return;
    } else {
        r = m_tracker->Results()[m_pos];
        r.x = std::clamp(ip.x - m_anchor.x, 0.0, m_frame.cols - r.width);
        r.y = std::clamp(ip.y - m_anchor.y, 0.0, m_frame.rows - r.height);
    }
    m_tracker->SetResult(m_pos, r);
    if (m_list) m_list->Refresh();
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// 色の変更を反映
void EditResult::OnHueChanged() {
    m_hueValue = static_cast<int>(SendMessage(m_hueBar, TBM_GETPOS, 0, 0));
    SetWindowTextW(m_hueText, std::to_wstring(m_hueValue).c_str());
    PostMessage(m_parent, WM_APP_HUE_CHANGED, m_hueValue, 0);
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

// 解析結果。画像の上に GDI で重ねる
void EditResult::DrawResult(HDC hdc, const View& v) {
    if (!m_tracker->IsAnalyzed(m_pos)) return;
    bool found = m_tracker->Found()[m_pos];
    cv::Scalar c = utils::hue_to_scalar(m_hueValue); // BGR
    // 失敗は赤で固定
    COLORREF color = found ? RGB(static_cast<int>(c[2]), static_cast<int>(c[1]), static_cast<int>(c[0])) : RGB(255, 0, 0);

    // 半透明の四角
    RECT r = ToView(m_tracker->Results()[m_pos], v, 0);
    HDC src = CreateCompatibleDC(hdc);
    HBITMAP bm = CreateCompatibleBitmap(hdc, 1, 1);
    HGDIOBJ old_bm = SelectObject(src, bm);
    SetPixelV(src, 0, 0, color);
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 128, 0 };
    AlphaBlend(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, src, 0, 0, 1, 1, bf);
    SelectObject(src, old_bm);
    DeleteObject(bm);
    DeleteDC(src);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(hdc, m_font);
    SetTextColor(hdc, color);
    const wchar_t* text = found ? L"OK" : L"ERROR";
    TextOutW(hdc, v.x + 6, v.y + 4, text, lstrlenW(text));
    SelectObject(hdc, old_font);
}

void EditResult::Paint(HDC hdc) {
    View v = GetView();
    RECT client;
    GetClientRect(m_hwnd, &client);

    // 上下のコントロール領域の背景
    HBRUSH face = GetSysColorBrush(COLOR_BTNFACE);
    RECT top = { 0, 0, client.right, v.top };
    RECT bottom = { 0, client.bottom - BottomHeight(), client.right, client.bottom };
    FillRect(hdc, &top, face);
    FillRect(hdc, &bottom, face);

    if (v.area_w <= 0 || v.area_h <= 0) return;

    // ちらつき防止のため、メモリ DC に描いてから転送
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, v.area_w, v.area_h);
    HGDIOBJ old_bmp = SelectObject(mem, bmp);

    RECT area = { 0, 0, v.area_w, v.area_h };
    FillRect(mem, &area, (HBRUSH)GetStockObject(BLACK_BRUSH));

    if (!m_frame.empty()) {
        DrawFrame(mem, v);
        DrawResult(mem, v);
    }

    BitBlt(hdc, 0, v.top, v.area_w, v.area_h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

LRESULT CALLBACK EditResult::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    EditResult* self = reinterpret_cast<EditResult*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE:
        self = reinterpret_cast<EditResult*>(
            reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
        return DefWindowProc(hwnd, msg, wp, lp);

    case WM_SIZE: {
        if (self->m_trackbar) {
            int W  = LOWORD(lp);
            int H  = HIWORD(lp);
            auto DIP = [self](int dip) { return utils::FromDIP(dip, self->m_dpi); };

            // 上: 再生速度
            int ey = DIP(5);
            SetWindowPos(self->m_speedLabel, nullptr, DIP(8), ey + DIP(3), DIP(44), DIP(20), SWP_NOZORDER);
            SetWindowPos(self->m_speedEdit, nullptr, DIP(56), ey, DIP(56), DIP(22), SWP_NOZORDER);
            SetWindowPos(self->m_speedX, nullptr, DIP(116), ey + DIP(3), DIP(16), DIP(20), SWP_NOZORDER);

            // 上: トラッキング手法
            SetWindowPos(self->m_methodLabel, nullptr, DIP(148), ey + DIP(3), DIP(50), DIP(20), SWP_NOZORDER);
            SetWindowPos(self->m_methodCombo, nullptr, DIP(202), ey, DIP(120), DIP(200), SWP_NOZORDER);

            // 上: Pre-track
            SetWindowPos(self->m_listBtn, nullptr, DIP(332), ey, DIP(90), DIP(22), SWP_NOZORDER);
            SetWindowPos(self->m_pretrackBtn, nullptr, DIP(430), ey, DIP(80), DIP(22), SWP_NOZORDER);
            SetWindowPos(self->m_previewChk, nullptr, DIP(518), ey, DIP(140), DIP(22), SWP_NOZORDER);

            // 上2段目: 色
            int cy = DIP(33);
            SetWindowPos(self->m_hueLabel, nullptr, DIP(8), cy + DIP(3), DIP(44), DIP(20), SWP_NOZORDER);
            SetWindowPos(self->m_hueBar, nullptr, DIP(52), cy, DIP(180), DIP(24), SWP_NOZORDER);
            SetWindowPos(self->m_hueText, nullptr, DIP(234), cy + DIP(3), DIP(32), DIP(20), SWP_NOZORDER);

            // 下: スライダー
            int h   = self->TrackbarHeight();
            int top = H - self->BottomHeight();
            SetWindowPos(self->m_trackbar, nullptr, 0, top, W, h, SWP_NOZORDER);

            // ボタンは、スライダーの下に中央寄せで並べる
            // モードのボタンの右に、"Track" と解析のボタンを並べる
            int bw  = DIP(44);
            int bh  = DIP(28);
            int gap = DIP(2);
            int tw  = DIP(40); // "Track" の幅
            int mw  = DIP(28); // 区間ボタンの幅
            int lw  = self->LabelWidth();
            int total = bw * (BTN_COUNT - BTN_TO_START) + mw * BTN_TO_START + lw * 3 + tw + gap * (BTN_COUNT + 3);
            int x   = (W - total) / 2;
            int y   = top + h + (self->ButtonRowHeight() - bh) / 2;
            auto PlaceLabel = [&](HWND label) {
                SetWindowPos(label, nullptr, x, y, lw, bh, SWP_NOZORDER);
                x += lw + gap;
            };
            PlaceLabel(self->m_startLabel);
            for (int i = 0; i < BTN_COUNT; i++) {
                int w = i < BTN_TO_START ? mw : bw;
                SetWindowPos(self->m_buttons[i], nullptr, x, y, w, bh, SWP_NOZORDER);
                x += w + gap;
                if (i == BTN_IN_MINUS) PlaceLabel(self->m_frameLabel);
                if (i == BTN_MARK_OUT) PlaceLabel(self->m_endLabel);
                if (i == BTN_MODE) {
                    SetWindowPos(self->m_trackLabel, nullptr, x, y + DIP(4), tw, DIP(20), SWP_NOZORDER);
                    x += tw + gap;
                }
            }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        self->Paint(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        // 長押しの連続切り替えを防止
        if (wp == VK_SPACE && (lp & (1 << 30))) return 0;
        if (self->OnKey(wp)) return 0;
        break;

    case WM_CHAR:
        if (self->OnChar(static_cast<wchar_t>(wp), (lp & (1 << 30)) != 0)) return 0;
        break;

    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        self->OnMouseDown({ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        return 0;

    case WM_MOUSEMOVE:
        self->OnMouseMove({ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) });
        return 0;

    case WM_LBUTTONUP:
        self->EndDrag();
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && self->m_playDir == 0 && self->m_trackDir == 0) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            LPCWSTR cur = nullptr;
            switch (self->HitTest(p)) {
            case HIT_TL: case HIT_BR: cur = IDC_SIZENWSE; break;
            case HIT_TR: case HIT_BL: cur = IDC_SIZENESW; break;
            case HIT_LEFT: case HIT_RIGHT: cur = IDC_SIZEWE; break;
            case HIT_TOP: case HIT_BOTTOM: cur = IDC_SIZENS; break;
            case HIT_INSIDE: cur = IDC_SIZEALL; break;
            case HIT_EMPTY:  cur = IDC_CROSS; break;
            default: break;
            }
            if (cur) {
                SetCursor(LoadCursor(nullptr, cur));
                return TRUE;
            }
        }
        break;

    case WM_COMMAND:
        if (LOWORD(wp) == ID_SPEED && HIWORD(wp) == EN_CHANGE) {
            self->OnSpeedChanged();
        } else if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) >= ID_BTN_FIRST && LOWORD(wp) < ID_BTN_FIRST + BTN_COUNT) {
            self->OnButton(LOWORD(wp) - ID_BTN_FIRST);
            // キー操作のためフォーカスを戻す
            SetFocus(hwnd);
        } else if (LOWORD(wp) == ID_RESULTLIST && HIWORD(wp) == BN_CLICKED) {
            self->OpenList();
        } else if (LOWORD(wp) == ID_PRETRACK && HIWORD(wp) == BN_CLICKED) {
            self->OpenPreTrack();
        } else if (LOWORD(wp) == ID_PREVIEW && HIWORD(wp) == BN_CLICKED) {
            self->LoadFrame();
            SetFocus(hwnd);
        } else if (LOWORD(wp) == ID_METHOD && HIWORD(wp) == CBN_CLOSEUP) {
            SetFocus(hwnd);
        }
        return 0;

    case WM_TIMER:
        if (wp == TIMER_PLAY) self->StepPlay();
        if (wp == TIMER_TRACK) self->OnTrackTimer();
        if (wp == TIMER_RELOAD) {
            KillTimer(hwnd, TIMER_RELOAD);
            self->m_reloadPending = false;
            self->LoadFrame();
        }
        return 0;

    case WM_HSCROLL:
        if (reinterpret_cast<HWND>(lp) == self->m_hueBar) {
            self->OnHueChanged();
            if (LOWORD(wp) == TB_ENDTRACK) SetFocus(hwnd);
        }
        if (reinterpret_cast<HWND>(lp) == self->m_trackbar) {
            self->StopPlay();
            self->StopTrack();
            self->ShowFrame(static_cast<int>(SendMessage(self->m_trackbar, TBM_GETPOS, 0, 0)));
            if (LOWORD(wp) == TB_ENDTRACK) SetFocus(hwnd);
        }
        return 0;

    case WM_APP_RESULTLIST_SELECTED:
        self->StopPlay();
        self->StopTrack();
        self->Goto(static_cast<int>(wp));
        return 0;

    case WM_APP_PRETRACK_CHANGED:
        // 連続する変更はまとめて反映
        if (!self->m_reloadPending) {
            self->m_reloadPending = true;
            SetTimer(hwnd, TIMER_RELOAD, 50, nullptr);
        }
        return 0;

    case WM_APP_PRETRACK_CLOSED:
        self->m_pretrackWnd = nullptr;
        EnableWindow(self->m_pretrackBtn, TRUE);
        return 0;

    case WM_APP_RESULTLIST_COMMAND:
        if (self->m_list) self->RunRowCommand(static_cast<RowCommand>(wp), self->m_list->SelectedRows());
        return 0;

    case WM_APP_RESULTLIST_CLOSED:
        // 結果一覧が閉じられた
        self->m_list = nullptr;
        EnableWindow(self->m_listBtn, TRUE);
        return 0;

    case WM_CLOSE:
        self->SaveLayout();
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        // 本体へ通知 (操作ボタンの再有効化用)
        PostMessage(self->m_parent, WM_APP_EDITRESULT_CLOSED, 0, 0);
        self->StopPlay();
        self->m_tracker->EndTrack();
        if (self->m_font) DeleteObject(self->m_font);
        if (self->m_labelFont) DeleteObject(self->m_labelFont);
        delete self;
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

EditResult* EditResult::Create(HWND parent, Tracker* tracker, HINSTANCE hInst, EDIT_HANDLE* edit_handle, int hueValue, double wndScale, int method) {
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    if (!s_registered) {
        WNDCLASSEXW wcex   = {};
        wcex.cbSize        = sizeof(wcex);
        wcex.lpszClassName = CLASS_NAME;
        wcex.lpfnWndProc   = WndProc;
        wcex.hInstance     = hInst;
        wcex.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassExW(&wcex);
        s_registered = true;
    }

    auto* dlg = new EditResult();
    dlg->m_tracker     = tracker;
    dlg->m_edit_handle = edit_handle;
    dlg->m_hInst       = hInst;
    dlg->m_hueValue    = hueValue;
    dlg->m_parent      = parent;
    dlg->m_dpi         = GetDpiForWindow(parent);

    // 新規解析時は現在の範囲を確定
    if (!tracker->HasResult() && !tracker->RangeIsSet()) tracker->CommitRange(tracker->GetSelectRange(edit_handle));

    // Wnd Scale が有効ならモニタに対する割合
    // 無効ならプロジェクトの解像度で表示する。
    EDIT_INFO info{};
    edit_handle->get_edit_info(&info, sizeof(info));
    double scale = 1.0;
    if (wndScale >= 0.0 && wndScale < 1.01) {
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfo(MonitorFromWindow(parent, MONITOR_DEFAULTTONEAREST), &mi);
        scale = std::min((mi.rcMonitor.right - mi.rcMonitor.left) * wndScale / info.width,
                         (mi.rcMonitor.bottom - mi.rcMonitor.top) * wndScale / info.height);
    }
    // FPS 取得
    if (info.rate > 0 && info.scale > 0) {
        dlg->m_fps = static_cast<double>(info.rate) / info.scale;
    }
    int client_w = std::max(utils::FromDIP(930, dlg->m_dpi), static_cast<int>(info.width * scale));
    int client_h = static_cast<int>(info.height * scale) + dlg->TopHeight() + dlg->BottomHeight();

    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    DWORD exStyle = WS_EX_APPWINDOW;
    RECT rc = { 0, 0, client_w, client_h };
    AdjustWindowRectExForDpi(&rc, style, FALSE, exStyle, dlg->m_dpi);
    dlg->m_calc = { rc.right - rc.left, rc.bottom - rc.top };

    HWND hwnd = CreateWindowExW(
        exStyle, CLASS_NAME, L"Edit Result", style,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        parent, nullptr, hInst, dlg);
    if (!hwnd) {
        delete dlg;
        return nullptr;
    }

    dlg->m_font = CreateFontW(
        -utils::FromDIP(16, dlg->m_dpi), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Yu Gothic UI");
    dlg->m_labelFont = CreateFontW(
        -utils::FromDIP(12, dlg->m_dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Yu Gothic UI");

    // 再生速度の倍率
    dlg->m_speedLabel = CreateWindowExW(0, WC_STATIC, L"Speed", WS_VISIBLE | WS_CHILD | SS_LEFT,
        0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
    dlg->m_speedEdit = CreateWindowExW(WS_EX_CLIENTEDGE, WC_EDIT, L"1.0",
        WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SPEED)), hInst, nullptr);
    dlg->m_speedX = CreateWindowExW(0, WC_STATIC, L"x", WS_VISIBLE | WS_CHILD | SS_LEFT,
        0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);

    // トラッキング手法。内容は mainframe と同じ
    dlg->m_methodLabel = CreateWindowExW(0, WC_STATIC, L"Method", WS_VISIBLE | WS_CHILD | SS_LEFT,
        0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
    dlg->m_methodCombo = CreateWindowExW(0, WC_COMBOBOX, nullptr,
        WS_VISIBLE | WS_CHILD | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_METHOD)), hInst, nullptr);
    for (int i = 0; i < METHOD_N; i++) {
        SendMessage(dlg->m_methodCombo, CB_ADDSTRING, 0, (LPARAM)track_method[i]);
    }
    SendMessage(dlg->m_methodCombo, CB_SETCURSEL, std::clamp(method, 0, METHOD_N - 1), 0);

    // 結果一覧の表示
    dlg->m_listBtn = CreateWindowExW(0, WC_BUTTON, L"Result List",
        WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_RESULTLIST)), hInst, nullptr);

    // Pre-track の設定と表示切替
    dlg->m_pretrackBtn = CreateWindowExW(0, WC_BUTTON, L"Pre-track",
        WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_PRETRACK)), hInst, nullptr);
    dlg->m_previewChk = CreateWindowExW(0, WC_BUTTON, L"Pre-track Preview",
        WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_PREVIEW)), hInst, nullptr);
    SendMessage(dlg->m_previewChk, BM_SETCHECK, BST_CHECKED, 0);

    // 成功色
    auto CreateStatic = [&](const wchar_t* text) {
        return CreateWindowExW(0, WC_STATIC, text, WS_VISIBLE | WS_CHILD | SS_LEFT,
            0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
    };
    auto CreateHueBar = [&](int hue) {
        HWND bar = CreateWindowExW(0, TRACKBAR_CLASS, nullptr,
            WS_VISIBLE | WS_CHILD | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
            0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
        SendMessage(bar, TBM_SETRANGE, TRUE, MAKELPARAM(0, 359));
        SendMessage(bar, TBM_SETPOS, TRUE, hue);
        return bar;
    };
    dlg->m_hueLabel = CreateStatic(L"Hue");
    dlg->m_hueBar   = CreateHueBar(hueValue);
    dlg->m_hueText  = CreateStatic(std::to_wstring(hueValue).c_str());

    // フレーム番号
    dlg->m_frameLabel = CreateWindowExW(
        0, WC_STATIC, L"0",
        WS_VISIBLE | WS_CHILD | SS_CENTER | SS_CENTERIMAGE,
        0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);

    // 解析区間のフレーム番号
    auto CreateFrameLabel = [&]() {
        return CreateWindowExW(
            0, WC_STATIC, L"",
            WS_VISIBLE | WS_CHILD | SS_CENTER | SS_CENTERIMAGE,
            0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
    };
    dlg->m_startLabel = CreateFrameLabel();
    dlg->m_endLabel   = CreateFrameLabel();
    // 前回の解析区間を復元
    int last = dlg->LastPos();
    int out  = tracker->MarkOut() < 0 ? last : std::min(tracker->MarkOut(), last);
    dlg->SetMarks(std::clamp(tracker->MarkIn(), 0, last), out);

    // フレームのスライダー
    dlg->m_trackbar = CreateWindowExW(
        0, TRACKBAR_CLASS, nullptr,
        WS_VISIBLE | WS_CHILD | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS,
        0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
    SendMessage(dlg->m_trackbar, TBM_SETRANGE, TRUE, MAKELPARAM(0, dlg->LastPos()));
    SendMessage(dlg->m_trackbar, TBM_SETPOS, TRUE, 0);

    // 再生・コマ送り・Track のボタン
    dlg->m_trackLabel = CreateWindowExW(0, WC_STATIC, L"Track", WS_VISIBLE | WS_CHILD | SS_CENTER,
        0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
    for (int i = 0; i < BTN_COUNT; i++) {
        dlg->m_buttons[i] = CreateWindowExW(
            0, WC_BUTTON, BTN_TEXT[i], WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
            0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_FIRST + i)), hInst, nullptr);
    }

    // フォント適用
    EnumChildWindows(hwnd, [](HWND ctrl, LPARAM font) -> BOOL {
        SendMessage(ctrl, WM_SETFONT, static_cast<WPARAM>(font), TRUE);
        return TRUE;
    }, reinterpret_cast<LPARAM>(dlg->m_labelFont));

    // 配置を反映
    RECT cr;
    GetClientRect(hwnd, &cr);
    SendMessage(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(cr.right, cr.bottom));

    // 本体のモニタの左上に配置
    HWND host = edit_handle->get_host_app_window();
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(MonitorFromWindow(host ? host : parent, MONITOR_DEFAULTTONEAREST), &mi);
    // 前回の配置を復元。画面外なら無視
    const EditLayout saved = s_layout;
    auto OnScreen = [](const RECT& r) { return MonitorFromRect(&r, MONITOR_DEFAULTTONULL) != nullptr; };
    int x = mi.rcMonitor.left, y = mi.rcMonitor.top, w = 0, h = 0;
    UINT flags = SWP_NOSIZE;
    if (saved.valid && OnScreen(saved.edit)) {
        x = saved.edit.left;
        y = saved.edit.top;
        // Wnd Scale の計算値が同じなら、大きさも復元
        if (saved.calc.cx == dlg->m_calc.cx && saved.calc.cy == dlg->m_calc.cy) {
            w = saved.edit.right - saved.edit.left;
            h = saved.edit.bottom - saved.edit.top;
            flags = 0;
        }
    }
    SetWindowPos(hwnd, HWND_TOP, x, y, w, h, flags);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    dlg->ShowFrame(0);
    if (saved.valid) {
        if (saved.listOpen) dlg->OpenList(OnScreen(saved.list) ? &saved.list : nullptr);
        if (saved.pretrackOpen) {
            POINT pt = { saved.pretrack.left, saved.pretrack.top };
            dlg->OpenPreTrack(OnScreen(saved.pretrack) ? &pt : nullptr);
        }
    }
    SetFocus(hwnd);

    return dlg;
}
