#pragma once
#include <windows.h>
#include <vector>
#include "tracker/tracker.hpp"

// 解析結果を一覧表示するウィンドウ。EditResult から開く
class ResultList {
public:
    static ResultList* Create(HWND owner, Tracker* tracker, HINSTANCE hInst, const RECT* rect = nullptr);
    HWND Hwnd() const { return m_hwnd; }

    // スライダーが指しているフレーム位置を設定し、該当行を強調表示
    void SetCurrent(int pos);

    // 解析区間の行を強調表示
    void SetMarks(int in, int out);

    // 現在の行を再描画
    void Refresh();

    // 全行を再描画
    void RefreshAll();

    std::vector<int> SelectedRows() const;

    // Paste の有効状態
    void SetCanPaste(bool canPaste) { m_canPaste = canPaste; }

private:
    HWND     m_hwnd     = nullptr;
    HWND     m_owner    = nullptr; // 閉じたことを通知する先
    HWND     m_listView = nullptr;
    HFONT    m_font     = nullptr;
    Tracker* m_tracker  = nullptr;
    int      m_current  = -1;
    int      m_markIn   = -1;      // 解析開始行
    int      m_markOut  = -1;      // 解析終了行
    bool     m_syncing  = false;   // コードから選択を変更中
    int      m_clicked  = -1;      // 一覧で操作した行
    bool     m_canPaste = false;

    int      RowCount() const;
    bool     IsMark(int row) const { return row == m_markIn || row == m_markOut; }
    COLORREF RowColor(int row) const;
    void     GetCellText(int row, int col, wchar_t* buf, int len) const;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool s_registered;
};
