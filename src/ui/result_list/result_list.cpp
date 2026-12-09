#include "result_list.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include <commctrl.h>
#include <algorithm>
#include <format>
#include <string>

static constexpr wchar_t CLASS_NAME[] = L"MotionTracker_ResultList";

// 行の背景色
static constexpr COLORREF COLOR_OK      = RGB(0xcc, 0xff, 0xcc);
static constexpr COLORREF COLOR_CURRENT = RGB(0x00, 0xff, 0xff);
static constexpr COLORREF COLOR_MARK    = RGB(0xff, 0xff, 0x80);
static constexpr COLORREF COLOR_ERROR   = RGB(0xff, 0xc0, 0xc0);
static constexpr COLORREF COLOR_NONE    = RGB(0xff, 0xff, 0xff); // 未解析

bool ResultList::s_registered = false;

// 操作キーを所有者へ転送
static LRESULT CALLBACK ListKeyProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR owner) {
    bool trackKey = msg == WM_CHAR && (wp == L'<' || wp == L':' || wp == L';' || wp == L'>');
    if (trackKey || (msg == WM_KEYDOWN && wp == VK_SPACE)) {
        SendMessage(reinterpret_cast<HWND>(owner), msg, wp, lp);
        return 0;
    }
    if (msg == WM_KEYDOWN) {
        bool ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
        // 元に戻す操作は所有者へ
        if (ctrl && wp == 'Z') {
            SendMessage(reinterpret_cast<HWND>(owner), msg, wp, lp);
            return 0;
        }
        RowCommand command{};
        if (wp == VK_DELETE)       command = RowCommand::Delete;
        else if (ctrl && wp == 'X') command = RowCommand::Cut;
        else if (ctrl && wp == 'C') command = RowCommand::Copy;
        else if (ctrl && wp == 'V') command = RowCommand::Paste;
        if (command != RowCommand{}) {
            SendMessage(reinterpret_cast<HWND>(owner), WM_APP_RESULTLIST_COMMAND, static_cast<WPARAM>(command), 0);
            return 0;
        }
    }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp >= VK_LEFT && wp <= VK_DOWN) {
        bool modified = GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0;
        // 上下は行の移動と範囲選択
        if (modified || wp == VK_LEFT || wp == VK_RIGHT) {
            SendMessage(reinterpret_cast<HWND>(owner), msg, wp, lp);
            return 0;
        }
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(hwnd, ListKeyProc, id);
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// 選択範囲のフレーム数
int ResultList::RowCount() const {
    int analyzed = static_cast<int>(m_tracker->Results().size());
    int range    = m_tracker->RangeEnd() - m_tracker->RangeStart() + 1;
    return std::max(analyzed, range);
}

COLORREF ResultList::RowColor(int row) const {
    if (IsMark(row)) return COLOR_MARK;
    if (row == m_current) return COLOR_CURRENT;
    if (!m_tracker->IsAnalyzed(row)) return COLOR_NONE;
    return m_tracker->Found()[row] ? COLOR_OK : COLOR_ERROR;
}

// 列: frame, x, y, width, height
void ResultList::GetCellText(int row, int col, wchar_t* buf, int len) const {
    std::wstring text;
    const auto& results = m_tracker->Results();
    if (col == 0) {
        text = std::to_wstring(m_tracker->RangeStart() + row);
    } else if (m_tracker->IsAnalyzed(row)) {
        const cv::Rect2d& r = results[row];
        double v = col == 1 ? r.x : col == 2 ? r.y : col == 3 ? r.width : r.height;
        text = std::format(L"{:.2f}", v);
    }
    wcsncpy_s(buf, len, text.c_str(), _TRUNCATE);
}

void ResultList::SetMarks(int in, int out) {
    m_markIn  = in;
    m_markOut = out;
    InvalidateRect(m_listView, nullptr, FALSE);
}

void ResultList::Refresh() {
    if (m_current >= 0) ListView_RedrawItems(m_listView, m_current, m_current);
}

void ResultList::RefreshAll() {
    InvalidateRect(m_listView, nullptr, FALSE);
}

std::vector<int> ResultList::SelectedRows() const {
    std::vector<int> rows;
    for (int i = ListView_GetNextItem(m_listView, -1, LVNI_SELECTED); i >= 0;
         i = ListView_GetNextItem(m_listView, i, LVNI_SELECTED)) {
        rows.push_back(i);
    }
    return rows;
}

void ResultList::SetCurrent(int pos) {
    int old = m_current;
    m_current = pos;
    if (old >= 0) ListView_RedrawItems(m_listView, old, old);
    // 一覧の操作以外では選択行を現在の位置に合わせる
    if (pos != m_clicked) {
        m_syncing = true;
        ListView_SetItemState(m_listView, -1, 0, LVIS_SELECTED);
        ListView_SetItemState(m_listView, pos, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_SetSelectionMark(m_listView, pos);
        m_syncing = false;
    }
    m_clicked = -1;
    ListView_RedrawItems(m_listView, pos, pos);
    ListView_EnsureVisible(m_listView, pos, FALSE);
}

LRESULT CALLBACK ResultList::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ResultList* self = reinterpret_cast<ResultList*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE:
        self = reinterpret_cast<ResultList*>(
            reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
        return DefWindowProc(hwnd, msg, wp, lp);

    case WM_SIZE:
        if (self->m_listView) {
            SetWindowPos(self->m_listView, nullptr, 0, 0, LOWORD(lp), HIWORD(lp), SWP_NOZORDER);
        }
        return 0;

    case WM_NOTIFY: {
        auto* hdr = reinterpret_cast<NMHDR*>(lp);
        if (hdr->hwndFrom != self->m_listView) break;

        // 仮想リストの表示内容
        if (hdr->code == LVN_GETDISPINFOW) {
            auto* di = reinterpret_cast<NMLVDISPINFOW*>(lp);
            if (di->item.mask & LVIF_TEXT) {
                self->GetCellText(di->item.iItem, di->item.iSubItem, di->item.pszText, di->item.cchTextMax);
            }
            return 0;
        }
        // 操作した行を所有者へ通知
        if (hdr->code == LVN_ITEMCHANGED) {
            auto* nm = reinterpret_cast<NMLISTVIEW*>(lp);
            bool focused = (nm->uNewState & LVIS_FOCUSED) && !(nm->uOldState & LVIS_FOCUSED);
            if (!self->m_syncing && focused && nm->iItem >= 0) {
                self->m_clicked = nm->iItem;
                PostMessage(self->m_owner, WM_APP_RESULTLIST_SELECTED, nm->iItem, 0);
            }
            return 0;
        }
        // 右クリックメニュー
        if (hdr->code == NM_RCLICK) {
            if (ListView_GetSelectedCount(self->m_listView) == 0) return 0;
            HMENU menu = CreatePopupMenu();
            auto Add = [menu](RowCommand command, const wchar_t* text, bool enable) {
                AppendMenuW(menu, enable ? MF_STRING : MF_STRING | MF_GRAYED, static_cast<UINT_PTR>(command), text);
            };
            Add(RowCommand::Cut,    L"Cut",    true);
            Add(RowCommand::Copy,   L"Copy",   true);
            Add(RowCommand::Paste,  L"Paste",  self->m_canPaste);
            Add(RowCommand::Delete, L"Delete", true);
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            Add(RowCommand::SetIn,  L"Set In Point",  true);
            Add(RowCommand::SetOut, L"Set Out Point", true);
            POINT p;
            GetCursorPos(&p);
            int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            if (cmd != 0) SendMessage(self->m_owner, WM_APP_RESULTLIST_COMMAND, cmd, 0);
            return 0;
        }
        // 行の背景色
        if (hdr->code == NM_CUSTOMDRAW) {
            auto* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lp);
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                int row = static_cast<int>(cd->nmcd.dwItemSpec);
                // 選択色より区間の色を優先
                if (self->IsMark(row)) cd->nmcd.uItemState &= ~CDIS_SELECTED;
                cd->clrTextBk = self->RowColor(row);
                return CDRF_NEWFONT;
            }
            return CDRF_DODEFAULT;
        }
        break;
    }

    case WM_DESTROY:
        // 所有者へ通知 (ポインタを無効化してもらう)
        SendMessage(self->m_owner, WM_APP_RESULTLIST_CLOSED, 0, 0);
        if (self->m_font) DeleteObject(self->m_font);
        delete self;
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

ResultList* ResultList::Create(HWND owner, Tracker* tracker, HINSTANCE hInst, const RECT* rect) {
    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    if (!s_registered) {
        WNDCLASSEXW wcex   = {};
        wcex.cbSize        = sizeof(wcex);
        wcex.lpszClassName = CLASS_NAME;
        wcex.lpfnWndProc   = WndProc;
        wcex.hInstance     = hInst;
        wcex.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wcex.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassExW(&wcex);
        s_registered = true;
    }

    auto* dlg = new ResultList();
    dlg->m_owner   = owner;
    dlg->m_tracker = tracker;

    UINT dpi = GetDpiForWindow(owner);
    auto DIP = [dpi](int dip) { return utils::FromDIP(dip, dpi); };

    // 所有者の中央に配置
    RECT orc;
    GetWindowRect(owner, &orc);

    // EditResult と一緒に閉じる
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU;
    RECT rc = { 0, 0, DIP(80 + 90 * 4 + 24), 0 };
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, dpi);

    HWND hwnd = CreateWindowExW(
        0, CLASS_NAME, L"Result List", style,
        rect ? rect->left : orc.left + (orc.right - orc.left - (rc.right - rc.left)) / 2,
        rect ? rect->top : orc.top,
        rect ? rect->right - rect->left : rc.right - rc.left,
        rect ? rect->bottom - rect->top : orc.bottom - orc.top,
        owner, nullptr, hInst, dlg);
    if (!hwnd) {
        delete dlg;
        return nullptr;
    }

    dlg->m_font = CreateFontW(
        -DIP(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Yu Gothic UI");

    RECT client;
    GetClientRect(hwnd, &client);

    // 行数が多くても軽いように、仮想リストにする
    dlg->m_listView = CreateWindowExW(
        0, WC_LISTVIEWW, nullptr,
        WS_VISIBLE | WS_CHILD | LVS_REPORT | LVS_OWNERDATA,
        0, 0, client.right, client.bottom,
        hwnd, nullptr, hInst, nullptr);
    SendMessage(dlg->m_listView, WM_SETFONT, (WPARAM)dlg->m_font, TRUE);
    SetWindowSubclass(dlg->m_listView, ListKeyProc, 1, reinterpret_cast<DWORD_PTR>(owner));
    ListView_SetExtendedListViewStyle(dlg->m_listView,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);

    auto AddColumn = [&](int idx, const wchar_t* text, int colWidth) {
        LVCOLUMNW col = {};
        col.mask    = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = const_cast<LPWSTR>(text);
        col.cx      = DIP(colWidth);
        ListView_InsertColumn(dlg->m_listView, idx, &col);
    };
    AddColumn(0, L"frame", 80);
    AddColumn(1, L"x", 90);
    AddColumn(2, L"y", 90);
    AddColumn(3, L"width", 90);
    AddColumn(4, L"height", 90);

    ListView_SetItemCountEx(dlg->m_listView, dlg->RowCount(), LVSICF_NOINVALIDATEALL);

    ShowWindow(hwnd, SW_SHOWNA);
    UpdateWindow(hwnd);
    return dlg;
}
