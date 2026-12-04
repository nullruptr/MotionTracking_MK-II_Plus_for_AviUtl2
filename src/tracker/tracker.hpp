#pragma once

#include <string>
#include <vector>
#include <atomic>
#include <windows.h>
#include "opencv2/tracking.hpp"
#include "opencv2/video/tracking.hpp"
#include "aviutl2_sdk/plugin2.h"
#include "aviutl2_sdk/logger2.h"
#include "opencv2/core/utility.hpp"
#include "opencv2/highgui.hpp"
#include "opencv2/tracking.hpp"
#include "opencv2/objdetect.hpp"
#include "opencv2/video.hpp"
#include "opencv2/video/tracking.hpp"
#include "utils.hpp"
#include "constants.hpp"

// フレーム範囲選択のフレーム位置
struct RangeResult {
    int start = -1;
    int end   = -1;
};

// 画像格納場所
struct RenderParam {
    cv::Mat* image;
};

// Pre-track の設定値 (OK で確定したものを保持)
struct PreTrackSettings {
    bool bgs_enable   = false;
    bool hsv_enable   = false;
    int  bgs_range    = 30;
    bool bgs_shadow   = false;
    int  bgs_nmix     = 5;
    int  bgs_bgratio  = 70;
    int  bgs_d2t      = 400;
    int  bgs_mode     = 3; // KNN(Mask)
    int  hsv_mode     = 0;
};

enum class TrackingMethod {
    MIL       = 0,
    KCF       = 1,
    CSRT      = 2,
    DaSiamRPN = 3,
    Nano      = 4,
    Vit       = 5,
};

// Clear Result の処理分岐用
// デフォルトはFull設定
enum class ClearMode {
    Full,    // Clear Result ボタンが押されたとき、バウンディングボックス含めリセット
    Partial, // ダイアログの x からリセットされたとき、バウンディングボックスは保持
};


class Tracker {
public:
    Tracker() = default;

    void SetModelDir(const std::string& dir);
    void SetBox(cv::Rect2d box);
    bool Run(EDIT_HANDLE* edit, OBJECT_LAYER_FRAME olf, TrackingMethod method);
    bool Analyze(EDIT_HANDLE* edit, TrackingMethod method);
    bool Analyze2(EDIT_HANDLE* edit, TrackingMethod method);
    void Clear(ClearMode mode = ClearMode::Full);
    bool SelectObject(EDIT_HANDLE* edit, int hueValue, double wndScale);
    // 指定位置の結果を書き換える
    void SetResult(int pos, const cv::Rect2d& rect);
    // 保存した結果へ戻す
    void RestoreResults(std::vector<cv::Rect2d> results, std::vector<bool> found) {
        m_track_result = std::move(results);
        m_track_found  = std::move(found);
    }
    // Edit Result の解析区間を保持
    int  MarkIn()  const { return m_markIn; }
    int  MarkOut() const { return m_markOut; }
    void SetMarks(int in, int out) { m_markIn = in; m_markOut = out; }
    // 指定位置の結果を削除
    void EraseResult(int pos);
    // 判定込みで結果を貼り付け
    void PutResult(int pos, const cv::Rect2d& rect, bool found);
    // 指定位置の結果を起点に追跡を準備
    bool BeginTrack(EDIT_HANDLE* edit, TrackingMethod method, int pos);
    // 指定位置を追跡して結果を更新
    bool TrackTo(EDIT_HANDLE* edit, int pos);
    void EndTrack() { m_stepTracker.release(); }
    // 現在の Range モードで範囲を取得 (取れなければ 0~最大フレーム)
    RangeResult GetSelectRange(EDIT_HANDLE* edit);
    // トラッキング結果をトラックバー付きウィンドウでプレビュー表示
    void ShowResultWindow(EDIT_HANDLE* edit, double wndScale);

    const std::vector<cv::Rect2d>& Results()    const { return m_track_result; }
    const std::vector<bool>&       Found()      const { return m_track_found; }
    bool HasResult()  const { return !m_track_result.empty(); }
    // 四角がある (解析済みか、編集で置いた) フレームか
    bool IsAnalyzed(int pos) const {
        return pos >= 0 && static_cast<size_t>(pos) < m_track_result.size() && !m_track_result[pos].empty();
    }
    int  RangeStart() const { return m_range.start; }
    int  RangeEnd()   const { return m_range.end; }
    void SetRangeMode(int mode) { m_rangeMode = mode; }
    bool RangeIsSet() const { return m_rangeSet; }
    bool HasSelection() const { return m_selectObj; }
    // 開始フレームが変わると選び直しが必要
    bool NeedsReselect(const RangeResult& r) const { return m_selectObj && r.start != m_selectFrame; }
    void CommitRange(const RangeResult& r);
    // 結果の位置合わせに使うので m_range は残す
    void ClearRange() { m_rangeSet = false; }
    PreTrackSettings& PreTrackParams() { return m_pretrack; }

    // 解析情報をプログレスバーに渡すため
    std::atomic<int>    m_progress_current = 0;
    std::atomic<int>    m_progress_total   = 0;
    std::atomic<double> m_progress_fps     = 0.0;
    std::atomic<bool>   m_analyzing        = false;
    std::atomic<bool> m_cancel = false; // ダイアログをxしたらtrueにして、解析処理中止
private:
    // 引数固定のため、static
    static void OnMouse(int event, int x, int y, int flags, void* userdata);
    // ShowResultWindow のトラックバーコールバック (引数固定のため、static)
    static void OnResultTrackbarChange(int pos, void* userdata);
    RangeResult m_range;
    int  m_rangeMode = 1; // range_mode の添字
    bool m_rangeSet  = false;
    PreTrackSettings m_pretrack;
    // モデル選択
    cv::Ptr<cv::Tracker> CreateTracker(TrackingMethod method);
    cv::Mat RenderFrame(EDIT_HANDLE* edit, int frame);
    // 選択範囲描画関数
    void UpdateObjectSelectionWindow(int x1, int y1, int x2, int y2);

    // モデルディレクトリ有無判定。
    // OpenCV Error が出てクラッシュするので、未然に防止
    // https://e-penguiner.com/cpp-function-check-file-exist/
    bool IsFileExist(const std::string& path);
    bool MBModelNotFound();

    std::vector<std::string> m_v_modelPath;

    std::string             m_modelDir;
    std::vector<cv::Rect2d> m_track_result;

    // 追跡結果 true or false
    std::vector<bool>       m_track_found;
    // 状態
    int        m_hueValue  = 180;
    // imshow ウィンドウのリサイズ倍率。1.01以上は無効(既定倍率を使用)を意味する
    double     m_wndScale  = 1.01;
    cv::Mat    m_image;
    cv::Rect2d m_boundingBox;
    cv::Ptr<cv::Tracker> m_stepTracker; // コマ送り解析用
    cv::Rect   m_stepBox;               // 直前の追跡結果
    int        m_selectFrame = -1; // 対象を選択したフレーム
    int        m_markIn  = 0;      // 解析開始位置
    int        m_markOut = -1;     // 解析終了位置で負は末尾
    bool       m_selectObj = false;
    bool       m_startSel  = false;
    bool       m_cv3_err   = false;
};
