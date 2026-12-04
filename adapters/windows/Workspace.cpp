#include "NotesStore.h"
#include "WindowsText.h"
#include "WorkspaceStyle.h"

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <richedit.h>

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

namespace {

using tagnotes::Note;
using tagnotes::NotesError;
using tagnotes::NotesStore;
using tagnotes::Tags;
using tagnotes::windowsText;
namespace strings = tagnotes::strings;
namespace style = tagnotes::style;
using style::Canvas;
using style::Icon;

constexpr wchar_t windowClass[] = L"TagnotesWorkspace";
constexpr wchar_t lineBreaks[] = L"\r\n\v\f\x0085\x2028\x2029";
constexpr UINT loadWorkspace = WM_APP + 1;
enum Command : WORD {
    newNote = 100, clearFilters, filterList, noteList, titleEdit, bodyEdit,
    tagInput, addTag, openTagEditor, closeTagEditor, resetFilters, filterChip, noteChip,
    saveNote, deleteNote, cancelDraft, retryLoad, firstNote, confirmDelete,
    minimizeFrame, maximizeFrame, closeFrame,
};

std::wstring textOf(HWND control) {
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(control)) + 1, L'\0');
    text.resize(GetWindowTextW(control, text.data(), static_cast<int>(text.size())));
    return text;
}

std::wstring_view trim(std::wstring_view text) {
    constexpr wchar_t space[] = L" \t\r\n\v\f\x0085\x00a0\x1680\x2000\x2001\x2002\x2003\x2004\x2005\x2006\x2007\x2008\x2009\x200a\x2028\x2029\x202f\x205f\x3000";
    const auto first = text.find_first_not_of(space);
    if (first == std::wstring_view::npos) return {};
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}

std::wstring changeLineEndings(std::wstring_view text, std::wstring_view newline) {
    std::wstring result;
    result.reserve(text.size());
    for (size_t index = 0; index < text.size(); ++index) {
        const wchar_t current = text[index];
        if (current == L'\r' || current == L'\n') {
            if (current == L'\r' && index + 1 < text.size() && text[index + 1] == L'\n') ++index;
            result.append(newline);
        } else {
            result.push_back(current);
        }
    }
    return result;
}

struct NoteText {
    std::wstring title;
    std::wstring separator;
    std::wstring body;

    explicit NoteText(std::wstring_view text = {}) {
        const auto split = text.find_first_of(lineBreaks);
        title = text.substr(0, split);
        if (split != std::wstring_view::npos) {
            const size_t width = text.substr(split, 2) == L"\r\n" ? 2 : 1;
            separator = text.substr(split, width);
            body = text.substr(split + width);
        }
    }

    std::wstring withEdits(const std::wstring& newTitle, const std::wstring& editorBody) const {
        const auto newline = separator == L"\r\n" || separator == L"\r" ? separator : L"\n";
        const auto newBody = editorBody == changeLineEndings(body, L"\r\n")
            ? body : changeLineEndings(editorBody, newline);
        if (separator.empty() && newBody.empty()) return newTitle;
        return newTitle + (separator.empty() ? newline : separator) + newBody;
    }
};

std::wstring noteTitle(const NoteText& text) {
    const auto title = trim(text.title);
    return title.empty() ? windowsText()(strings::untitled) : std::wstring(title);
}

std::wstring_view preview(const NoteText& text) {
    const auto body = trim(text.body);
    return body.substr(0, body.find_first_of(lineBreaks));
}

bool matches(const Tags& filters, const Note& note) {
    return filters.empty() || std::ranges::any_of(filters, [&](const auto& tag) {
        return std::ranges::find(note.tags, tag) != note.tags.end();
    });
}

class Workspace {
public:
    explicit Workspace(HINSTANCE instance) : instance(instance), theme(instance) {}

    ~Workspace() {
        for (auto font : fonts()) if (font) DeleteObject(font);
        for (auto brush : {sidebarBrush, listBrush, paperBrush, whiteBrush, overlayBrush}) DeleteObject(brush);
        if (richEdit) FreeLibrary(richEdit);
    }

    HWND create(int show) {
        WNDCLASSW definition{};
        definition.lpfnWndProc = dispatch;
        definition.hInstance = instance;
        definition.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        definition.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        definition.lpszClassName = windowClass;
        if (!RegisterClassW(&definition)) return nullptr;
        dpi = GetDpiForSystem();
        constexpr DWORD standard = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        constexpr DWORD extended = WS_EX_CONTROLPARENT;
        RECT available{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &available, 0);
        const auto width = std::min(px(1280), static_cast<int>(available.right - available.left));
        const auto height = std::min(px(800), static_cast<int>(available.bottom - available.top));
        HWND result = CreateWindowExW(extended, windowClass, L"Tagnotes", standard, CW_USEDEFAULT, CW_USEDEFAULT,
                                     width, height, nullptr, nullptr, instance, this);
        if (result) {
            SetWindowPos(result, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            ShowWindow(result, show);
        }
        return result;
    }

    bool handleInput(const MSG& message) {
        if (message.hwnd == tagField && message.message == WM_KEYDOWN && message.wParam == VK_RETURN) {
            submitTag();
            return true;
        }
        if (tagEditorOpen) {
            if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
                hideTagEditor(true);
                return true;
            }
            if (message.message == WM_LBUTTONDOWN && message.hwnd != tagPanel &&
                message.hwnd != noteStrip.trailing && !IsChild(tagPanel, message.hwnd)) {
                hideTagEditor(false);
            }
        }
        return false;
    }

private:
    struct Strip {
        HWND window{}, trailing{};
        std::vector<HWND> chips;
        std::vector<int> widths;
        Tags labels;
        int offset = 0;
        int contentWidth = 0;
    };

    HINSTANCE instance;
    const tagnotes::WindowsText& localize = windowsText();
    style::WorkspaceStyle theme;
    HMODULE richEdit = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HWND window = nullptr;
    UINT dpi = 96;
    int sidebarWidth = 0;
    int listWidth = 0;
    HFONT badgeFont{}, smallFont{}, chipFont{}, buttonFont{}, cardFont{}, bodyFont{};
    HFONT bodySmallFont{}, statusFont{}, headingFont{}, brandFont{}, titleFont{}, emptyFont{}, dialogFont{};
    HBRUSH sidebarBrush = CreateSolidBrush(style::side), listBrush = CreateSolidBrush(style::list);
    HBRUSH paperBrush = CreateSolidBrush(style::paper), whiteBrush = CreateSolidBrush(style::white);
    HBRUSH overlayBrush = CreateSolidBrush(style::overlay);
    HWND brand{}, createButton{}, clearButton{}, tagsLabel{}, noTagsLabel{}, filters{};
    HWND listTop{}, listHeading{}, countLabel{}, filterHelp{}, resetButton{}, noteRows{};
    HWND statusLabel{}, titleField{}, editorTagsLabel{}, bodyField{}, saveButton{}, deleteButton{}, cancelButton{};
    HWND emptyLabel{}, emptyHint{}, emptyButton{}, retryButton{};
    HWND tagPanel{}, tagField{}, addButton{}, cancelTagButton{};
    std::array<HWND, 3> captionButtons{};
    int hotCaption = HTNOWHERE, pressedCaption = HTNOWHERE;
    Strip noteStrip, filterStrip;
    RECT editorRule{}, statusIcon{}, brandIcon{}, emptyIcon{};
    bool tagEditorOpen = false;
    bool modified = false;

    std::optional<NotesStore> store;
    std::vector<Note> notes;
    Tags availableTags, filterTags, sidebarTags, draftTags, originalTags;
    std::wstring currentId, previousId;
    NoteText originalText;
    bool loaded = false, drafting = false, editing = false, updating = false;

    int px(int logical) const { return MulDiv(logical, static_cast<int>(dpi), 96); }

    std::array<HFONT, 13> fonts() const {
        return {badgeFont, smallFont, chipFont, buttonFont, cardFont, bodyFont, bodySmallFont,
                statusFont, headingFont, brandFont, titleFont, emptyFont, dialogFont};
    }

    HWND control(const wchar_t* type, const wchar_t* text, DWORD flags = 0, WORD id = 0,
                 HWND parent = nullptr, DWORD extended = 0) {
        return CreateWindowExW(extended, type, text, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | flags,
                               0, 0, 0, 0, parent ? parent : window,
                               reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), instance, nullptr);
    }

    void makeControls() {
        constexpr DWORD rows = WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT |
                               LBS_OWNERDRAWFIXED | LBS_HASSTRINGS;
        brand = control(L"STATIC", L"Tagnotes", SS_NOPREFIX);
        createButton = button(localize(strings::newNote), newNote);
        clearButton = button(localize(strings::allNotes), clearFilters);
        tagsLabel = control(L"STATIC", localize(strings::tags), SS_NOPREFIX);
        noTagsLabel = control(L"STATIC", localize(strings::noTags), SS_NOPREFIX);
        filters = control(L"LISTBOX", L"", rows | LBS_MULTIPLESEL, filterList);
        listTop = control(L"STATIC", localize(strings::allNotes), SS_NOPREFIX | SS_CENTERIMAGE);
        listHeading = control(L"STATIC", localize(strings::notes), SS_NOPREFIX);
        countLabel = control(L"STATIC", L"", SS_NOPREFIX);
        filterHelp = control(L"STATIC", localize(strings::anySelectedTag), SS_NOPREFIX | SS_CENTERIMAGE);
        resetButton = button(localize(strings::reset), resetFilters);
        filterStrip.window = panel(WS_HSCROLL);
        noteRows = control(L"LISTBOX", L"", rows, noteList);
        statusLabel = control(L"STATIC", L"", SS_NOPREFIX | SS_CENTERIMAGE | SS_ENDELLIPSIS);
        titleField = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, titleEdit);
        SendMessageW(titleField, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(localize(strings::title)));
        editorTagsLabel = control(L"STATIC", localize(strings::tags), SS_NOPREFIX | SS_CENTERIMAGE);
        noteStrip.window = panel(WS_HSCROLL);
        noteStrip.trailing = button(localize(strings::tag), openTagEditor, noteStrip.window);
        constexpr DWORD editor = WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
        bodyField = control(richEdit ? MSFTEDIT_CLASS : L"EDIT", L"", editor, bodyEdit);
        if (richEdit) {
            SendMessageW(bodyField, EM_SETTEXTMODE, TM_PLAINTEXT | TM_MULTILEVELUNDO, 0);
            SendMessageW(bodyField, EM_SETEVENTMASK, 0, ENM_CHANGE);
            SendMessageW(bodyField, EM_SETBKGNDCOLOR, FALSE, style::paper);
            SendMessageW(bodyField, EM_EXLIMITTEXT, 0, 0x7ffffff0);
        } else {
            SendMessageW(bodyField, EM_SETLIMITTEXT, 0, 0);
        }
        saveButton = button(localize(strings::save), saveNote);
        deleteButton = button(localize(strings::deleteNote), deleteNote);
        cancelButton = button(localize(strings::cancelDraft), cancelDraft);
        emptyLabel = control(L"STATIC", localize(strings::loading), SS_NOPREFIX | SS_CENTER | SS_CENTERIMAGE);
        emptyHint = control(L"STATIC", L"", SS_NOPREFIX | SS_CENTER);
        emptyButton = button(localize(strings::createNote), firstNote);
        retryButton = button(localize(strings::retry), retryLoad);
        captionButtons = {button(localize(strings::minimize), minimizeFrame), button(localize(strings::maximize), maximizeFrame),
                          button(localize(strings::close), closeFrame)};
        for (auto caption : captionButtons) SetWindowSubclass(caption, captionDispatch, 1, 0);

        tagPanel = panel(0, false);
        tagField = control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, tagInput, tagPanel);
        SendMessageW(tagField, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(localize(strings::tagName)));
        cancelTagButton = button(localize(strings::cancel), closeTagEditor, tagPanel);
        addButton = button(localize(strings::add), addTag, tagPanel);
        SendMessageW(titleField, EM_SETLIMITTEXT, 0, 0);
        updateFonts();
        syncFilters();
        syncEditor();
    }

    HWND button(const wchar_t* text, WORD id, HWND parent = nullptr) {
        return control(L"BUTTON", text, WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY, id, parent);
    }

    HWND panel(DWORD flags, bool visible = true) {
        auto result = control(L"STATIC", L"", flags | WS_CLIPCHILDREN, 0, window, WS_EX_CONTROLPARENT);
        SetWindowSubclass(result, panelDispatch, 1, reinterpret_cast<DWORD_PTR>(this));
        if (!visible) ShowWindow(result, SW_HIDE);
        return result;
    }

    void updateFonts() {
        const auto previousFonts = fonts();
        badgeFont = theme.font(px(11), FW_MEDIUM);
        smallFont = theme.font(px(12));
        chipFont = theme.font(px(12), FW_MEDIUM);
        buttonFont = theme.font(px(13), FW_SEMIBOLD);
        cardFont = theme.font(px(15), FW_SEMIBOLD);
        bodyFont = theme.font(px(17));
        bodySmallFont = theme.font(px(14));
        statusFont = theme.font(px(13), FW_MEDIUM);
        headingFont = theme.font(px(24), FW_BOLD);
        brandFont = theme.font(px(23), FW_BOLD);
        titleFont = theme.font(px(38), FW_BOLD);
        emptyFont = theme.font(px(28), FW_BOLD);
        dialogFont = theme.font(px(21), FW_BOLD);
        const auto use = [](HWND field, HFONT font) { SendMessageW(field, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE); };
        use(brand, brandFont);
        for (HWND field : {tagsLabel, noTagsLabel, editorTagsLabel, countLabel, statusLabel, filterHelp}) use(field, smallFont);
        use(listTop, statusFont);
        use(listHeading, headingFont);
        use(emptyLabel, emptyFont);
        use(emptyHint, bodySmallFont);
        use(titleField, titleFont);
        use(bodyField, bodyFont);
        use(tagField, bodySmallFont);
        for (auto field : {titleField, bodyField, tagField}) {
            SendMessageW(field, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
        }
        SendMessageW(filters, LB_SETITEMHEIGHT, 0, px(40));
        SendMessageW(noteRows, LB_SETITEMHEIGHT, 0, px(94));
        for (auto old : previousFonts) if (old) DeleteObject(old);
    }

    void layout() {
        RECT area{};
        GetClientRect(window, &area);
        const int width = area.right;
        const int height = area.bottom;
        sidebarWidth = px(212);
        listWidth = std::clamp(MulDiv(width, 324, 1280), px(236), px(360));
        const int editorLeft = sidebarWidth + listWidth;
        const int editorWidth = width - editorLeft;
        const bool filtered = !filterTags.empty();
        const int listText = sidebarWidth + px(22);
        const int listTextWidth = listWidth - px(44);

        brandIcon = designRect(18, 82, 33, 33);
        move(brand, px(62), px(84), px(128), px(34));
        move(createButton, px(14), px(138), px(184), px(39));
        move(clearButton, px(12), px(200), px(188), px(39));
        move(tagsLabel, px(24), px(247), px(144), px(20));
        move(noTagsLabel, px(24), px(277), px(164), px(42));
        move(filters, px(12), px(268), px(188), height - px(282));

        move(listTop, listText, 0, listTextWidth, px(62));
        move(listHeading, listText, px(80), listTextWidth, px(33));
        move(filterHelp, listText, px(113), listTextWidth - px(66), px(23));
        move(resetButton, editorLeft - px(101), px(113), px(79), px(23));
        move(filterStrip.window, listText, px(145), listTextWidth, px(45));
        layoutStrip(filterStrip);
        const int extra = filtered && filterStrip.contentWidth > listTextWidth ? px(12) : 0;
        const int listY = px(filtered ? 208 : 152) + extra;
        move(countLabel, listText, px(filtered ? 182 : 115) + extra, listTextWidth, px(20));
        move(noteRows, sidebarWidth + px(12), listY, listWidth - px(24), height - listY - px(10));

        const int insets = std::clamp(editorWidth / 13, px(25), px(56));
        const int editorText = editorLeft + insets;
        const int editorTextWidth = editorWidth - 2 * insets;
        const bool compactActions = editorWidth < px(520);
        const int saveWidth = px(compactActions ? 93 : 106);
        const int actionWidth = px(compactActions ? 87 : 101);
        const int captionWidth = px(46);
        const int captionX = width - captionWidth * static_cast<int>(captionButtons.size());
        const int saveX = captionX - px(16) - saveWidth;
        const int actionX = saveX - px(9) - actionWidth;
        const int statusX = editorLeft + px(50);
        statusIcon = style::rect(editorLeft + px(27), px(24), px(15), px(15));
        editorRule = style::rect(editorText, px(229), editorTextWidth, px(1));
        move(statusLabel, statusX, 0, actionX - statusX - px(12), px(62));
        move(titleField, editorText, px(113), editorTextWidth, px(52));
        move(editorTagsLabel, editorText, px(180), px(39), px(28));
        move(noteStrip.window, editorText + px(44), px(180), editorTextWidth - px(44), px(45));
        move(bodyField, editorText, px(254), editorTextWidth - px(24), height - px(278));
        if (richEdit) {
            RECT content{};
            GetClientRect(bodyField, &content);
            SendMessageW(bodyField, EM_SETRECTNP, 0, reinterpret_cast<LPARAM>(&content));
        }
        move(saveButton, saveX, px(14), saveWidth, px(34));
        move(deleteButton, actionX, px(14), actionWidth, px(34));
        move(cancelButton, actionX, px(14), actionWidth, px(34));
        for (size_t i = 0; i < captionButtons.size(); ++i) {
            move(captionButtons[i], captionX + static_cast<int>(i) * captionWidth, 0, captionWidth, px(38));
        }
        SetWindowTextW(captionButtons[1], localize(IsZoomed(window) ? strings::restore : strings::maximize));

        const int emptyX = editorLeft + editorWidth / 2;
        const int emptyY = std::max(px(100), height * 237 / 800);
        emptyIcon = style::rect(emptyX - px(29), emptyY, px(58), px(58));
        move(emptyLabel, editorLeft + px(18), emptyY + px(81), editorWidth - px(36), px(39));
        move(emptyHint, editorLeft + px(26), emptyY + px(126), editorWidth - px(52), px(42));
        move(emptyButton, emptyX - px(84), emptyY + px(174), px(168), px(38));
        move(retryButton, emptyX - px(58), emptyY + px(174), px(116), px(38));
        layoutStrip(noteStrip);
        if (tagEditorOpen) positionTagEditor();
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }

    RECT designRect(int x, int y, int width, int height) const {
        return style::rect(px(x), px(y), px(width), px(height));
    }

    static void move(HWND field, int x, int y, int width, int height) {
        if (field) MoveWindow(field, x, y, std::max(width, 0), std::max(height, 0), TRUE);
    }

    void setChips(Strip& strip, const Tags& labels, WORD command) {
        if (strip.labels == labels) return;
        for (auto chip : strip.chips) DestroyWindow(chip);
        strip.labels = labels;
        strip.chips.clear();
        for (const auto& tag : labels) {
            const auto chip = button(tag.c_str(), command, strip.window);
            strip.chips.push_back(chip);
            SetWindowPos(chip, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        if (strip.trailing) SetWindowPos(strip.trailing, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        layoutStrip(strip);
    }

    void layoutStrip(Strip& strip) {
        if (!strip.window) return;
        const auto dc = GetDC(strip.window);
        strip.widths.clear();
        strip.contentWidth = 0;
        for (const auto& tag : strip.labels) {
            const int width = std::clamp(style::textWidth(dc, tag, chipFont) + px(39), px(55), px(172));
            strip.widths.push_back(width);
            strip.contentWidth += width + px(7);
        }
        ReleaseDC(strip.window, dc);
        strip.contentWidth += strip.trailing ? px(71) : strip.chips.empty() ? 0 : -px(7);
        scrollStrip(strip, strip.offset);
    }

    void scrollStrip(Strip& strip, int offset) {
        RECT area{};
        GetClientRect(strip.window, &area);
        const int width = area.right;
        strip.offset = std::clamp(offset, 0, std::max(strip.contentWidth - width, 0));
        SCROLLINFO scroll{sizeof(scroll), SIF_RANGE | SIF_PAGE | SIF_POS};
        scroll.nMax = std::max(strip.contentWidth - 1, 0);
        scroll.nPage = width;
        scroll.nPos = strip.offset;
        SetScrollInfo(strip.window, SB_HORZ, &scroll, TRUE);
        ShowScrollBar(strip.window, SB_HORZ, strip.contentWidth > width);
        int x = -strip.offset;
        for (size_t index = 0; index < strip.chips.size(); ++index) {
            move(strip.chips[index], x, 0, strip.widths[index], px(28));
            x += strip.widths[index] + px(7);
        }
        move(strip.trailing, x, 0, px(71), px(28));
        InvalidateRect(strip.window, nullptr, FALSE);
    }

    void revealChip(Strip& strip, HWND chip) {
        RECT bounds{}, area{};
        GetWindowRect(chip, &bounds);
        MapWindowPoints(nullptr, strip.window, reinterpret_cast<POINT*>(&bounds), 2);
        GetClientRect(strip.window, &area);
        if (bounds.left < 0) scrollStrip(strip, strip.offset + bounds.left);
        else if (bounds.right > area.right) scrollStrip(strip, strip.offset + bounds.right - area.right);
    }

    bool scrollMessage(Strip& strip, WORD action) {
        SCROLLINFO scroll{sizeof(scroll), SIF_TRACKPOS};
        GetScrollInfo(strip.window, SB_HORZ, &scroll);
        int position = strip.offset;
        switch (action) {
        case SB_LINELEFT: position -= px(28); break;
        case SB_LINERIGHT: position += px(28); break;
        case SB_PAGELEFT: position -= px(120); break;
        case SB_PAGERIGHT: position += px(120); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: position = scroll.nTrackPos; break;
        case SB_LEFT: position = 0; break;
        case SB_RIGHT: position = strip.contentWidth; break;
        default: return false;
        }
        scrollStrip(strip, position);
        return true;
    }

    void replaceItems(HWND list, const Tags& strings) {
        const auto scroll = SendMessageW(list, LB_GETTOPINDEX, 0, 0);
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        for (const auto& text : strings) SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
        if (scroll != LB_ERR && scroll < static_cast<LRESULT>(strings.size())) SendMessageW(list, LB_SETTOPINDEX, scroll, 0);
        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list, nullptr, TRUE);
    }

    void syncFilters() {
        sidebarTags = availableTags;
        for (const auto& tag : filterTags) {
            if (std::ranges::find(sidebarTags, tag) == sidebarTags.end()) sidebarTags.push_back(tag);
        }
        std::ranges::sort(sidebarTags);
        replaceItems(filters, sidebarTags);
        for (size_t index = 0; index < sidebarTags.size(); ++index) {
            if (std::ranges::find(filterTags, sidebarTags[index]) != filterTags.end()) {
                SendMessageW(filters, LB_SETSEL, TRUE, index);
            }
        }
        const bool filtered = !filterTags.empty();
        EnableWindow(clearButton, loaded);
        InvalidateRect(clearButton, nullptr, TRUE);
        SetWindowTextW(listTop, localize(filtered ? strings::filterNotes : strings::allNotes));
        SetWindowTextW(listHeading, localize(filtered ? strings::byTag : strings::notes));
        ShowWindow(noTagsLabel, loaded && sidebarTags.empty() ? SW_SHOWNA : SW_HIDE);
        ShowWindow(filters, sidebarTags.empty() ? SW_HIDE : SW_SHOWNA);
        for (auto field : {filterHelp, resetButton, filterStrip.window}) ShowWindow(field, filtered ? SW_SHOWNA : SW_HIDE);
        setChips(filterStrip, filterTags, filterChip);
    }

    void selectCurrentRow() {
        const auto current = std::ranges::find(notes, currentId, &Note::id);
        const auto selected = current == notes.end() ? -1 : current - notes.begin();
        SendMessageW(noteRows, LB_SETCURSEL, static_cast<WPARAM>(selected), 0);
    }

    void syncNotes() {
        Tags titles;
        titles.reserve(notes.size());
        for (const auto& note : notes) titles.push_back(noteTitle(NoteText(note.text)));
        replaceItems(noteRows, titles);
        selectCurrentRow();
        SetWindowTextW(countLabel, loaded ? localize.noteCount(notes.size()).c_str() : L"");
    }

    std::wstring draftText() const {
        return originalText.withEdits(textOf(titleField), bodyText());
    }

    bool dirty() const {
        return editing && (draftTags != originalTags || textOf(titleField) != originalText.title ||
                           bodyText() != changeLineEndings(originalText.body, L"\r\n"));
    }

    std::wstring bodyText() const {
        if (!richEdit) return textOf(bodyField);
        GETTEXTLENGTHEX length{GTL_NUMCHARS | GTL_USECRLF | GTL_PRECISE, 1200};
        const auto size = SendMessageW(bodyField, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&length), 0);
        if (size <= 0) return {};
        std::wstring value(static_cast<size_t>(size) + 1, L'\0');
        GETTEXTEX request{static_cast<DWORD>(value.size() * sizeof(wchar_t)), GT_USECRLF, 1200, nullptr, nullptr};
        value.resize(SendMessageW(bodyField, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&request),
                                  reinterpret_cast<LPARAM>(value.data())));
        return value;
    }

    void formatBody() const {
        if (!richEdit) return;
        CHARFORMATW color{};
        color.cbSize = sizeof(color);
        color.dwMask = CFM_COLOR;
        color.crTextColor = style::ink;
        SendMessageW(bodyField, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&color));
        PARAFORMAT2 spacing{};
        spacing.cbSize = sizeof(spacing);
        spacing.dwMask = PFM_LINESPACING;
        spacing.bLineSpacingRule = 4; // Exact line height, measured in twips.
        spacing.dyLineSpacing = 390;
        SendMessageW(bodyField, EM_SETSEL, 0, -1);
        SendMessageW(bodyField, EM_SETPARAFORMAT, 0, reinterpret_cast<LPARAM>(&spacing));
        SendMessageW(bodyField, EM_SETSEL, 0, 0);
        SendMessageW(bodyField, EM_EMPTYUNDOBUFFER, 0, 0);
    }

    void updateActions() {
        const auto input = textOf(tagField);
        const auto tag = trim(input);
        modified = dirty();
        EnableWindow(saveButton, editing && modified && !trim(draftText()).empty());
        EnableWindow(addButton, editing && !tag.empty() && std::ranges::find(draftTags, tag) == draftTags.end());
        EnableWindow(createButton, loaded && !drafting);
        SetWindowTextW(statusLabel, localize(drafting ? strings::draft : modified ? strings::unsavedChanges : strings::saved));
        InvalidateRect(window, &statusIcon, FALSE);
    }

    void syncEditor() {
        updating = true;
        hideTagEditor(false);
        SetWindowTextW(titleField, originalText.title.c_str());
        SetWindowTextW(bodyField, changeLineEndings(originalText.body, L"\r\n").c_str());
        formatBody();
        setChips(noteStrip, draftTags, noteChip);
        updating = false;
        for (HWND field : {statusLabel, titleField, editorTagsLabel, noteStrip.window, bodyField, saveButton}) {
            ShowWindow(field, editing ? SW_SHOWNA : SW_HIDE);
        }
        ShowWindow(deleteButton, editing && !drafting ? SW_SHOWNA : SW_HIDE);
        ShowWindow(cancelButton, drafting ? SW_SHOWNA : SW_HIDE);
        SetWindowTextW(emptyLabel, localize(!loaded ? strings::loadErrorTitle :
                            filterTags.empty() ? strings::noNotes : strings::noMatchingNotes));
        SetWindowTextW(emptyHint, localize(filterTags.empty() ? strings::firstNoteHint : strings::noMatchesHint));
        ShowWindow(emptyLabel, editing ? SW_HIDE : SW_SHOWNA);
        ShowWindow(emptyHint, loaded && !editing ? SW_SHOWNA : SW_HIDE);
        ShowWindow(emptyButton, loaded && !editing && filterTags.empty() ? SW_SHOWNA : SW_HIDE);
        ShowWindow(retryButton, loaded ? SW_HIDE : SW_SHOWNA);
        updateActions();
        layout();
    }

    void openNote(const Note* note) {
        currentId = note ? note->id : L"";
        originalText = note ? NoteText(note->text) : NoteText();
        originalTags = note ? note->tags : Tags{};
        draftTags = originalTags;
        drafting = false;
        editing = note != nullptr;
        syncEditor();
        selectCurrentRow();
    }

    void openPreferred(const std::wstring& id) {
        const auto found = std::ranges::find(notes, id, &Note::id);
        openNote(found != notes.end() ? &*found : notes.empty() ? nullptr : &notes.front());
    }

    bool confirmDiscard() const {
        if (!dirty()) return true;
        return MessageBoxExW(window, localize(strings::discardChanges), L"Tagnotes",
                             MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2, localize.dialogLanguage()) == IDYES;
    }

    void report(const wchar_t* message, const NotesError& error) const {
        const auto details = std::wstring(message) + L"\n\n" + error.message;
        MessageBoxExW(window, details.c_str(), L"Tagnotes", MB_OK | MB_ICONERROR, localize.dialogLanguage());
    }

    void refresh(Tags requested) {
        try {
            if (!store) store.emplace(dataDirectory());
            auto snapshot = store->load(requested);
            notes = std::move(snapshot.notes);
            availableTags = std::move(snapshot.tags);
            filterTags = std::move(requested);
            loaded = true;
            syncFilters();
            openPreferred(currentId);
            syncNotes();
        } catch (const NotesError& error) {
            syncFilters();
            if (!loaded) syncEditor();
            report(localize(strings::loadFailed), error);
        }
    }

    void changeFilters(Tags requested) {
        if (requested == filterTags) return;
        if (confirmDiscard()) refresh(std::move(requested));
        else syncFilters();
    }

    void chooseNote() {
        const LRESULT index = SendMessageW(noteRows, LB_GETCURSEL, 0, 0);
        if (index < 0 || static_cast<size_t>(index) >= notes.size() || notes[index].id == currentId) return;
        if (confirmDiscard()) openNote(&notes[index]);
        else selectCurrentRow();
    }

    void beginNote() {
        if (!loaded || drafting || !confirmDiscard()) return;
        previousId = currentId;
        currentId.clear();
        originalText = NoteText();
        originalTags.clear();
        draftTags.clear();
        drafting = editing = true;
        syncEditor();
        selectCurrentRow();
        SetFocus(titleField);
    }

    void save() {
        if (!IsWindowEnabled(saveButton)) return;
        try {
            auto result = store->save(currentId, draftText(), draftTags);
            availableTags = std::move(result.tags);
            const auto id = result.note.id;
            std::erase_if(notes, [&](const Note& note) { return note.id == id; });
            if (matches(filterTags, result.note)) {
                notes.push_back(std::move(result.note));
                std::ranges::sort(notes, std::greater<>(), &Note::id);
            }
            syncFilters();
            openPreferred(id);
            syncNotes();
        } catch (const NotesError& error) {
            report(localize(strings::saveFailed), error);
        }
    }

    void remove() {
        if (currentId.empty() || !confirmDeletion()) return;
        try {
            availableTags = store->remove(currentId);
            const auto found = std::ranges::find(notes, currentId, &Note::id);
            const auto index = static_cast<size_t>(found - notes.begin());
            if (found != notes.end()) notes.erase(found);
            syncFilters();
            openNote(notes.empty() ? nullptr : &notes[std::min(index, notes.size() - 1)]);
            syncNotes();
        } catch (const NotesError& error) {
            report(localize(strings::deleteFailed), error);
        }
    }

    static std::filesystem::path dataDirectory() {
#ifndef NDEBUG
        const DWORD capacity = GetEnvironmentVariableW(L"TAGNOTES_TEST_DATA", nullptr, 0);
        if (capacity > 1) {
            std::wstring path(capacity, L'\0');
            const auto length = GetEnvironmentVariableW(L"TAGNOTES_TEST_DATA", path.data(), capacity);
            if (length > 0 && length < capacity) {
                path.resize(length);
                return path;
            }
        }
#endif
        return tagnotes::userDataDirectory();
    }

    void positionTagEditor() {
        RECT anchor{}, area{};
        GetWindowRect(noteStrip.trailing, &anchor);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&anchor), 2);
        GetClientRect(window, &area);
        const int right = area.right;
        const int left = sidebarWidth + listWidth + px(12);
        const int x = std::clamp(static_cast<int>(anchor.left) - px(2), left, std::max(left, right - px(296)));
        const int y = anchor.bottom + px(11);
        SetWindowPos(tagPanel, HWND_TOP, x, y, px(284), px(161), SWP_NOACTIVATE | SWP_SHOWWINDOW);
        const auto shape = CreateRoundRectRgn(0, 0, px(284) + 1, px(161) + 1, px(24), px(24));
        if (!SetWindowRgn(tagPanel, shape, TRUE)) DeleteObject(shape);
        move(tagField, px(26), px(58), px(231), px(22));
        move(cancelTagButton, px(90), px(110), px(75), px(34));
        move(addButton, px(173), px(110), px(96), px(34));
    }

    void showTagEditor() {
        if (!editing) return;
        if (tagEditorOpen) {
            hideTagEditor(true);
            return;
        }
        revealChip(noteStrip, noteStrip.trailing);
        tagEditorOpen = true;
        positionTagEditor();
        SetWindowTextW(tagField, L"");
        SetFocus(tagField);
        updateActions();
    }

    void hideTagEditor(bool returnFocus) {
        if (!tagEditorOpen) return;
        tagEditorOpen = false;
        ShowWindow(tagPanel, SW_HIDE);
        if (returnFocus) SetFocus(noteStrip.trailing);
    }

    void submitTag() {
        if (!tagEditorOpen || !IsWindowEnabled(addButton)) return;
        draftTags.emplace_back(trim(textOf(tagField)));
        std::ranges::sort(draftTags);
        hideTagEditor(true);
        setChips(noteStrip, draftTags, noteChip);
        revealChip(noteStrip, noteStrip.trailing);
        updateActions();
    }

    void clickChip(Strip& strip, HWND chip, WORD event) {
        if (event == BN_SETFOCUS) {
            revealChip(strip, chip);
            return;
        }
        if (event != BN_CLICKED) return;
        const auto pos = std::ranges::find(strip.chips, chip);
        if (pos == strip.chips.end()) return;
        const auto index = pos - strip.chips.begin();
        if (&strip == &noteStrip) {
            draftTags.erase(draftTags.begin() + index);
            setChips(noteStrip, draftTags, noteChip);
            SetFocus(noteStrip.trailing);
            updateActions();
        } else {
            auto requested = filterTags;
            requested.erase(requested.begin() + index);
            changeFilters(std::move(requested));
            SetFocus(IsWindowVisible(resetButton) ? resetButton : clearButton);
        }
    }

    void command(WORD id, WORD event, HWND source) {
        if (updating) return;
        if (id == noteChip || id == filterChip) {
            clickChip(id == noteChip ? noteStrip : filterStrip, source, event);
            return;
        }
        if (id == openTagEditor && event == BN_SETFOCUS) {
            revealChip(noteStrip, source);
            return;
        }
        if (event == BN_SETFOCUS || event == BN_KILLFOCUS) return;
        switch (id) {
        case minimizeFrame: captionAction(HTMINBUTTON); break;
        case maximizeFrame: captionAction(HTMAXBUTTON); break;
        case closeFrame: captionAction(HTCLOSE); break;
        case newNote: case firstNote: beginNote(); break;
        case saveNote: save(); break;
        case deleteNote: remove(); break;
        case retryLoad: refresh(filterTags); break;
        case cancelDraft:
            if (drafting && confirmDiscard()) openPreferred(previousId);
            break;
        case clearFilters: case resetFilters: changeFilters({}); break;
        case filterList:
            if (event == LBN_SELCHANGE) {
                Tags requested;
                for (size_t index = 0; index < sidebarTags.size(); ++index) {
                    if (SendMessageW(filters, LB_GETSEL, index, 0) > 0) requested.push_back(sidebarTags[index]);
                }
                changeFilters(std::move(requested));
            }
            break;
        case noteList:
            if (event == LBN_SELCHANGE) chooseNote();
            break;
        case titleEdit: case bodyEdit: case tagInput:
            if (event == EN_CHANGE) updateActions();
            break;
        case openTagEditor: showTagEditor(); break;
        case closeTagEditor: hideTagEditor(true); break;
        case addTag: submitTag(); break;
        }
    }

    void drawItem(const DRAWITEMSTRUCT& item) const {
        if (item.CtlType == ODT_BUTTON) {
            drawButton(item);
            return;
        }
        const auto bounds = item.rcItem;
        const int x = bounds.left;
        const int y = bounds.top;
        const int w = bounds.right - x;
        Canvas canvas(item.hDC);
        if (item.CtlID == filterList) {
            FillRect(item.hDC, &bounds, sidebarBrush);
            if (item.itemID < sidebarTags.size()) {
                const auto& tag = sidebarTags[item.itemID];
                const bool selected = std::ranges::find(filterTags, tag) != filterTags.end();
                if (selected) {
                    canvas.box(style::rect(x, y, w, px(37)), px(7), style::sideInset);
                }
                canvas.dot(x + px(15), y + px(14), px(9), style::tagColors(tag).dot);
                style::text(item.hDC, tag, style::rect(x + px(39), y, w - px(77), px(37)),
                            selected ? buttonFont : statusFont, selected ? style::sideText : style::sideMuted);
                if (selected) canvas.icon(Icon::check, bounds.right - px(31), y + px(11), px(15), style::lime);
            }
        } else if (item.CtlID == noteList) {
            FillRect(item.hDC, &bounds, listBrush);
            if (item.itemID < notes.size()) {
                const auto& note = notes[item.itemID];
                const NoteText text(note.text);
                const bool selected = note.id == currentId;
                if (selected) {
                    canvas.box(style::rect(x, y, w, px(89)), px(8), style::selected, style::selectedLine);
                    canvas.box(style::rect(x, y + px(17), px(3), px(45)), px(2), style::accent);
                } else {
                    canvas.box(style::rect(x + px(13), y + px(92), w - px(26), px(1)), 0, style::line);
                }
                style::text(item.hDC, noteTitle(text), style::rect(x + px(14), y + px(10), w - px(28), px(22)),
                            cardFont, style::ink);
                style::text(item.hDC, preview(text), style::rect(x + px(14), y + px(33), w - px(28), px(20)),
                            smallFont, style::muted);
                int chipX = x + px(14);
                for (const auto& tag : note.tags) {
                    const int available = bounds.right - px(14) - chipX;
                    if (available < px(44)) break;
                    const auto width = std::min({style::textWidth(item.hDC, tag, badgeFont) + px(28), px(151), available});
                    const auto chip = style::rect(chipX, y + px(58), width, px(21));
                    drawChip(item.hDC, canvas, tag, chip, false);
                    chipX = chip.right + px(7);
                }
            }
        }
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
            RECT focus = style::rect(x + px(2), y + px(2), w - px(4), px(item.CtlID == filterList ? 33 : 85));
            DrawFocusRect(item.hDC, &focus);
        }
    }

    void drawChip(HDC dc, Canvas& canvas, std::wstring_view label, RECT bounds, bool removable) const {
        const auto colors = style::tagColors(label);
        const int middle = (bounds.top + bounds.bottom) / 2;
        canvas.box(bounds, px(5), colors.fill);
        canvas.dot(bounds.left + px(8), middle - px(3), px(6), colors.dot);
        auto textBounds = bounds;
        textBounds.left += px(19);
        textBounds.right -= px(removable ? 20 : 6);
        style::text(dc, label, textBounds, removable ? chipFont : badgeFont, colors.text);
        if (removable) canvas.icon(Icon::close, bounds.right - px(17), middle - px(5), px(11), colors.text);
    }

    void drawButton(const DRAWITEMSTRUCT& item) const {
        const auto id = item.CtlID;
        if (id == minimizeFrame || id == maximizeFrame || id == closeFrame) {
            drawCaptionButton(item);
            return;
        }
        const auto bounds = item.rcItem;
        const int middle = (bounds.top + bounds.bottom) / 2;
        const bool disabled = (item.itemState & ODS_DISABLED) != 0;
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        Canvas canvas(item.hDC);
        const auto base = id == newNote || id == clearFilters ? sidebarBrush :
                          id == resetFilters || id == filterChip ? listBrush : paperBrush;
        FillRect(item.hDC, &bounds, base);

        auto color = style::ink;
        auto textBounds = bounds;
        UINT alignment = DT_CENTER;
        std::optional<Icon> icon;
        int iconSize = px(15);
        int iconLeft = bounds.left + px(12);
        if (id == noteChip || id == filterChip) {
            drawChip(item.hDC, canvas, textOf(item.hwndItem), bounds, true);
        } else {
            switch (id) {
            case newNote:
                canvas.box(bounds, px(7), disabled ? style::sideInset : pressed ? style::limeHover : style::lime);
                color = disabled ? style::sideMuted : style::side;
                icon = Icon::plus;
                style::text(item.hDC, L"Ctrl+N", style::rect(bounds.right - px(45), bounds.top, px(37),
                            bounds.bottom - bounds.top), badgeFont, color, DT_RIGHT);
                textBounds.right -= px(43);
                break;
            case clearFilters:
                if (filterTags.empty() || pressed) canvas.box(bounds, px(7), style::sideInset);
                color = filterTags.empty() ? style::sideText : style::sideMuted;
                icon = Icon::files;
                iconSize = px(17);
                break;
            case resetFilters:
                color = style::accentDark;
                alignment = DT_RIGHT;
                break;
            case deleteNote:
                if (pressed) canvas.box(bounds, px(7), style::dangerSoft);
                color = style::muted;
                icon = Icon::trash;
                break;
            case openTagEditor:
                icon = Icon::plus;
                [[fallthrough]];
            case cancelDraft: case closeTagEditor: case IDCANCEL:
                canvas.box(bounds, px(7), pressed ? style::list : style::paper, style::lineStrong);
                break;
            case confirmDelete:
                canvas.box(bounds, px(7), style::danger);
                color = style::white;
                break;
            case firstNote:
                icon = Icon::plus;
                [[fallthrough]];
            case saveNote: case addTag: case retryLoad:
                if (disabled) {
                    canvas.box(bounds, px(7), style::list, style::line);
                    color = style::dim;
                } else {
                    canvas.box(bounds, px(7), pressed ? style::accent : style::accentDark);
                    color = style::white;
                }
                break;
            }
            if (icon) {
                canvas.icon(*icon, iconLeft, middle - iconSize / 2, iconSize,
                            id == clearFilters ? style::lime : color);
                alignment = DT_LEFT;
                textBounds.left += px(id == clearFilters ? 40 : 34);
            }
            style::text(item.hDC, textOf(item.hwndItem), textBounds,
                        id == resetFilters ? chipFont : buttonFont, color, alignment);
        }
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
            RECT focus = bounds;
            InflateRect(&focus, -px(3), -px(3));
            DrawFocusRect(item.hDC, &focus);
        }
    }

    LRESULT colorControl(HDC dc, HWND controlWindow) const {
        HBRUSH brush = paperBrush;
        COLORREF background = style::paper;
        COLORREF text = style::ink;
        if (controlWindow == filters || controlWindow == brand || controlWindow == tagsLabel || controlWindow == noTagsLabel) {
            brush = sidebarBrush;
            background = style::side;
            text = controlWindow == brand ? style::sideText : style::sideMuted;
        } else if (controlWindow == listTop || controlWindow == listHeading || controlWindow == countLabel ||
                   controlWindow == noteRows || controlWindow == filterHelp) {
            brush = listBrush;
            background = style::list;
            if (controlWindow != listHeading) text = style::muted;
        } else if (controlWindow == tagField) {
            brush = whiteBrush;
            background = style::white;
        } else if (controlWindow == statusLabel || controlWindow == editorTagsLabel || controlWindow == emptyHint) {
            text = style::muted;
        }
        SetBkColor(dc, background);
        SetTextColor(dc, text);
        return reinterpret_cast<LRESULT>(brush);
    }

    void paintWorkspace(HDC dc) const {
        RECT area{};
        GetClientRect(window, &area);
        const int editorX = sidebarWidth + listWidth;
        const RECT left{0, 0, sidebarWidth, area.bottom};
        const RECT middle{sidebarWidth, 0, editorX, area.bottom};
        FillRect(dc, &left, sidebarBrush);
        FillRect(dc, &middle, listBrush);
        area.left = editorX;
        FillRect(dc, &area, paperBrush);
        Canvas canvas(dc);
        canvas.box(style::rect(sidebarWidth, px(62), area.right - sidebarWidth, px(1)), 0, style::line);
        canvas.box(style::rect(editorX - px(1), 0, px(1), area.bottom), 0, style::line);
        canvas.box(brandIcon, px(8), style::lime);
        canvas.icon(Icon::notebook, brandIcon.left + px(8), brandIcon.top + px(8), px(18), style::side);
        if (editing) {
            if (modified || drafting) canvas.dot(statusIcon.left + px(3), statusIcon.top + px(4), px(8), style::draft);
            else canvas.icon(Icon::check, statusIcon.left, statusIcon.top, px(15), style::accent);
            canvas.box(editorRule, 0, style::line);
        } else {
            canvas.box(emptyIcon, px(14), style::selected);
            canvas.icon(Icon::notebook, emptyIcon.left + px(15), emptyIcon.top + px(15), px(28), style::accentDark);
        }
    }

    void paintPanel(HWND surface, HDC dc) const {
        RECT area{};
        GetClientRect(surface, &area);
        if (surface != tagPanel) {
            FillRect(dc, &area, surface == filterStrip.window ? listBrush : paperBrush);
            return;
        }
        FillRect(dc, &area, paperBrush);
        Canvas canvas(dc);
        canvas.box(area, px(12), style::paper, style::lineStrong);
        canvas.box(designRect(15, 49, 254, 37), px(7), style::white, style::accent);
        style::text(dc, localize(strings::addTag), designRect(15, 13, 254, 25), cardFont, style::ink);
    }

    static LRESULT CALLBACK panelDispatch(HWND surface, UINT message, WPARAM wParam, LPARAM lParam,
                                          UINT_PTR, DWORD_PTR data) {
        auto& self = *reinterpret_cast<Workspace*>(data);
        switch (message) {
        case WM_COMMAND: case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: case WM_DRAWITEM:
            return SendMessageW(self.window, message, wParam, lParam);
        case WM_HSCROLL:
            if (surface == self.noteStrip.window || surface == self.filterStrip.window) {
                auto& strip = surface == self.noteStrip.window ? self.noteStrip : self.filterStrip;
                if (self.scrollMessage(strip, LOWORD(wParam))) return 0;
            }
            break;
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            const auto dc = BeginPaint(surface, &paint);
            self.paintPanel(surface, dc);
            EndPaint(surface, &paint);
            return 0;
        }
        }
        return DefSubclassProc(surface, message, wParam, lParam);
    }

    bool confirmDeletion() {
        RECT area{};
        GetClientRect(window, &area);
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&area), 2);
        const auto shade = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT,
                                           L"STATIC", L"", WS_POPUP, area.left, area.top, area.right - area.left,
                                           area.bottom - area.top, window, nullptr, instance, nullptr);
        if (shade) {
            SetWindowSubclass(shade, dimmerDispatch, 1, reinterpret_cast<DWORD_PTR>(overlayBrush));
            SetLayeredWindowAttributes(shade, 0, 192, LWA_ALPHA);
            ShowWindow(shade, SW_SHOWNOACTIVATE);
            UpdateWindow(shade);
        }

        struct alignas(DWORD) DialogTemplate {
            DLGTEMPLATE header{};
            WORD menu{}, windowClass{}, title{};
        } settings;
        settings.header.style = WS_POPUP | WS_CLIPCHILDREN | DS_MODALFRAME;
        settings.header.cx = 1;
        settings.header.cy = 1;
        const auto answer = DialogBoxIndirectParamW(instance, &settings.header, window, deleteDialog,
                                                     reinterpret_cast<LPARAM>(this));
        if (shade) DestroyWindow(shade);
        return answer == IDYES;
    }

    static LRESULT CALLBACK dimmerDispatch(HWND surface, UINT message, WPARAM wParam, LPARAM lParam,
                                           UINT_PTR, DWORD_PTR data) {
        if (message == WM_ERASEBKGND) return TRUE;
        if (message == WM_PAINT) {
            PAINTSTRUCT paint{};
            const auto dc = BeginPaint(surface, &paint);
            RECT area{};
            GetClientRect(surface, &area);
            FillRect(dc, &area, reinterpret_cast<HBRUSH>(data));
            EndPaint(surface, &paint);
            return 0;
        }
        return DefSubclassProc(surface, message, wParam, lParam);
    }

    static INT_PTR CALLBACK deleteDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_INITDIALOG) {
            auto& self = *reinterpret_cast<Workspace*>(lParam);
            SetWindowLongPtrW(dialog, DWLP_USER, lParam);
            SetWindowTextW(dialog, self.localize(strings::confirmDelete));
            RECT owner{};
            GetClientRect(self.window, &owner);
            MapWindowPoints(self.window, nullptr, reinterpret_cast<POINT*>(&owner), 2);
            const int w = self.px(448);
            const int h = self.px(207);
            SetWindowPos(dialog, HWND_TOP, (owner.left + owner.right - w) / 2,
                         owner.top + (owner.bottom - owner.top - h) / 2 - self.px(24), w, h, SWP_NOACTIVATE);
            const auto shape = CreateRoundRectRgn(0, 0, w + 1, h + 1, self.px(28), self.px(28));
            if (!SetWindowRgn(dialog, shape, TRUE)) DeleteObject(shape);
            const auto cancel = self.button(self.localize(strings::cancel), IDCANCEL, dialog);
            const auto confirm = self.button(self.localize(strings::deleteNote), confirmDelete, dialog);
            move(cancel, self.px(246), self.px(149), self.px(82), self.px(36));
            move(confirm, self.px(338), self.px(149), self.px(88), self.px(36));
            SendMessageW(dialog, DM_SETDEFID, IDCANCEL, 0);
            SetFocus(cancel);
            return FALSE;
        }
        auto* self = reinterpret_cast<Workspace*>(GetWindowLongPtrW(dialog, DWLP_USER));
        if (!self) return FALSE;
        switch (message) {
        case WM_COMMAND:
            if (HIWORD(wParam) != BN_CLICKED) return FALSE;
            if (LOWORD(wParam) == confirmDelete) { EndDialog(dialog, IDYES); return TRUE; }
            if (LOWORD(wParam) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
            return FALSE;
        case WM_CLOSE: EndDialog(dialog, IDCANCEL); return TRUE;
        case WM_ERASEBKGND: return TRUE;
        case WM_DRAWITEM: self->drawButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam)); return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            const auto dc = BeginPaint(dialog, &paint);
            self->paintDeleteDialog(dc);
            EndPaint(dialog, &paint);
            return TRUE;
        }
        }
        return FALSE;
    }

    void paintDeleteDialog(HDC dc) const {
        const auto bounds = designRect(0, 0, 448, 207);
        FillRect(dc, &bounds, paperBrush);
        Canvas canvas(dc);
        canvas.box(bounds, px(14), style::paper, style::lineStrong);
        canvas.box(designRect(21, 22, 43, 43), px(11), style::dangerSoft);
        canvas.icon(Icon::trash, px(32), px(33), px(21), style::danger);
        style::text(dc, localize(strings::confirmDelete), designRect(82, 21, 342, 31), dialogFont, style::ink);
        style::text(dc, localize.deletionMessage(noteTitle(originalText)),
                    designRect(82, 63, 337, 28), bodySmallFont, style::muted);
        style::text(dc, localize(strings::irreversibleDelete), designRect(82, 90, 337, 26), bodySmallFont, style::muted);
    }

    int resizeBorder(int metric) const {
        return GetSystemMetricsForDpi(metric, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    }

    LRESULT calculateClient(WPARAM wParam, LPARAM lParam) const {
        auto& client = wParam ? reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0]
                              : *reinterpret_cast<RECT*>(lParam);
        // Windows places the invisible resize margins outside the work area on maximize.
        if (IsZoomed(window)) InflateRect(&client, -resizeBorder(SM_CXSIZEFRAME), -resizeBorder(SM_CYSIZEFRAME));
        return 0;
    }

    int captionAt(POINT point) const {
        constexpr std::array hits{HTMINBUTTON, HTMAXBUTTON, HTCLOSE};
        for (size_t i = 0; i < captionButtons.size(); ++i) {
            RECT bounds{};
            GetWindowRect(captionButtons[i], &bounds);
            MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&bounds), 2);
            if (PtInRect(&bounds, point)) return hits[i];
        }
        return HTNOWHERE;
    }

    LRESULT hitTest(LPARAM lParam) const {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(window, &point);
        RECT area{};
        GetClientRect(window, &area);
        if (!PtInRect(&area, point)) return HTNOWHERE;

        const auto caption = captionAt(point);
        // The system recognizes HTMAXBUTTON for the Windows 11 Snap Layouts flyout.
        if (caption != HTNOWHERE && (IsZoomed(window) || point.y >= px(3))) return caption;
        if (!IsZoomed(window)) {
            const auto x = resizeBorder(SM_CXSIZEFRAME);
            const auto y = resizeBorder(SM_CYSIZEFRAME);
            const bool left = point.x < x;
            const bool right = point.x >= area.right - x;
            if (point.y < y) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
            if (point.y >= area.bottom - y) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
        }
        if (point.y >= px(62)) return HTCLIENT;
        const auto child = ChildWindowFromPointEx(window, point, CWP_SKIPINVISIBLE);
        if (child == saveButton || child == deleteButton || child == cancelButton) return HTCLIENT;
        return HTCAPTION;
    }

    static bool isCaptionButton(WPARAM hit) {
        return hit == HTMINBUTTON || hit == HTMAXBUTTON || hit == HTCLOSE;
    }

    void redrawCaption() const {
        for (auto button : captionButtons) if (button) InvalidateRect(button, nullptr, FALSE);
    }

    void setHotCaption(int hit) {
        if (hit == hotCaption) return;
        hotCaption = hit;
        redrawCaption();
    }

    void captionAction(int hit) const {
        UINT command = SC_CLOSE;
        if (hit == HTMINBUTTON) command = SC_MINIMIZE;
        if (hit == HTMAXBUTTON) command = IsZoomed(window) ? SC_RESTORE : SC_MAXIMIZE;
        PostMessageW(window, WM_SYSCOMMAND, command, 0);
    }

    void drawCaptionButton(const DRAWITEMSTRUCT& item) const {
        const int hit = item.CtlID == minimizeFrame ? HTMINBUTTON : item.CtlID == maximizeFrame ? HTMAXBUTTON : HTCLOSE;
        const bool hot = hit == hotCaption;
        const bool down = (item.itemState & ODS_SELECTED) || (hot && hit == pressedCaption);
        const bool closing = hit == HTCLOSE && (hot || down);
        auto background = style::paper;
        if (closing) background = down ? style::danger : style::rgb(0xC42B1C);
        else if (hot || down) background = down ? style::selectedLine : style::selected;
        FillRect(item.hDC, &item.rcItem, paperBrush);
        Canvas canvas(item.hDC);
        canvas.box(item.rcItem, 0, background);
        const auto icon = hit == HTMINBUTTON ? Icon::minimize : hit == HTCLOSE ? Icon::close :
                          IsZoomed(window) ? Icon::restore : Icon::maximize;
        const auto color = closing ? style::white : GetActiveWindow() == window ? style::ink : style::dim;
        const int size = px(15);
        canvas.icon(icon, (item.rcItem.left + item.rcItem.right - size) / 2,
                    (item.rcItem.top + item.rcItem.bottom - size) / 2, size, color);
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
            auto focus = item.rcItem;
            InflateRect(&focus, -px(3), -px(3));
            DrawFocusRect(item.hDC, &focus);
        }
    }

    static LRESULT CALLBACK captionDispatch(HWND button, UINT message, WPARAM wParam, LPARAM lParam,
                                            UINT_PTR, DWORD_PTR) {
        // Keep a real button for keyboard and accessibility, but route pointer input through the frame.
        if (message == WM_NCHITTEST) return HTTRANSPARENT;
        return DefSubclassProc(button, message, wParam, lParam);
    }

    LRESULT handle(UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
        case WM_CREATE:
            dpi = GetDpiForWindow(window);
            makeControls();
            SetWindowTextW(emptyLabel, localize(strings::loading));
            ShowWindow(retryButton, SW_HIDE);
            PostMessageW(window, loadWorkspace, 0, 0);
            return 0;
        case loadWorkspace: refresh({}); return 0;
        case WM_NCCALCSIZE: return calculateClient(wParam, lParam);
        case WM_NCHITTEST: return hitTest(lParam);
        case WM_NCACTIVATE:
            redrawCaption();
            return DefWindowProcW(window, message, wParam, -1);
        case WM_NCMOUSEMOVE: {
            setHotCaption(isCaptionButton(wParam) ? static_cast<int>(wParam) : HTNOWHERE);
            TRACKMOUSEEVENT track{sizeof(track), TME_NONCLIENT | TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            break;
        }
        case WM_NCMOUSELEAVE: setHotCaption(HTNOWHERE); break;
        case WM_NCLBUTTONDOWN: case WM_NCLBUTTONDBLCLK:
            if (isCaptionButton(wParam)) {
                pressedCaption = static_cast<int>(wParam);
                SetCapture(window);
                setHotCaption(pressedCaption);
                redrawCaption();
                return 0;
            }
            break;
        case WM_MOUSEMOVE:
            if (pressedCaption != HTNOWHERE) {
                setHotCaption(captionAt({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}));
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (pressedCaption != HTNOWHERE) {
                const int released = captionAt({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
                const int pressed = pressedCaption;
                ReleaseCapture();
                if (pressed == released) captionAction(pressed);
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            pressedCaption = HTNOWHERE;
            setHotCaption(HTNOWHERE);
            redrawCaption();
            break;
        case WM_COMMAND: command(LOWORD(wParam), HIWORD(wParam), reinterpret_cast<HWND>(lParam)); return 0;
        case WM_SIZE: if (wParam != SIZE_MINIMIZED) layout(); return 0;
        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
            limits->ptMinTrackSize = {px(920), px(550)};
            return 0;
        }
        case WM_DPICHANGED: {
            dpi = LOWORD(wParam);
            updateFonts();
            const auto& rect = *reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(window, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            layout();
            return 0;
        }
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            const auto dc = BeginPaint(window, &paint);
            paintWorkspace(dc);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_CTLCOLORSTATIC: case WM_CTLCOLORLISTBOX: case WM_CTLCOLOREDIT:
            return colorControl(reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam));
        case WM_MEASUREITEM:
            reinterpret_cast<MEASUREITEMSTRUCT*>(lParam)->itemHeight = px(wParam == filterList ? 40 : 94);
            return TRUE;
        case WM_DRAWITEM: drawItem(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam)); return TRUE;
        case WM_CLOSE: if (confirmDiscard()) DestroyWindow(window); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static LRESULT CALLBACK dispatch(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            auto* self = static_cast<Workspace*>(reinterpret_cast<const CREATESTRUCTW*>(lParam)->lpCreateParams);
            self->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        auto* self = reinterpret_cast<Workspace*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        return self ? self->handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    Workspace workspace(instance);
    const HWND window = workspace.create(show);
    if (!window) return 1;

    ACCEL shortcuts[]{{FVIRTKEY | FCONTROL, 'N', newNote}, {FVIRTKEY | FCONTROL, 'S', saveNote}};
    const HACCEL accelerators = CreateAcceleratorTableW(shortcuts, static_cast<int>(std::size(shortcuts)));
    MSG message{};
    BOOL result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        if ((accelerators && TranslateAcceleratorW(window, accelerators, &message)) ||
            workspace.handleInput(message) || IsDialogMessageW(window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (accelerators) DestroyAcceleratorTable(accelerators);
    return result < 0 ? 1 : static_cast<int>(message.wParam);
}
