#define _CRT_SECURE_NO_WARNINGS
#include "campus_form.h"
#include <string.h>
#include <commctrl.h>

#define FORM_MESSAGE (WM_APP + 40)
#define FORM_FOCUS (WM_APP + 41)

#define FIRST_EDIT_ID 200
#define FORM_TEXT_CAPACITY 1024

static const wchar_t FORM_PROPERTY[] = L"CampusGuide.Form";
static const wchar_t EDIT_PROPERTY[] = L"CampusGuide.EditProc";

static LRESULT CALLBACK editWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    HWND parent = GetParent(window);
    CampusForm *form = (CampusForm *)GetPropW(parent, FORM_PROPERTY);
    WNDPROC previous = (WNDPROC)GetPropW(window, EDIT_PROPERTY);
    if (form && message == WM_KEYDOWN && wParam == VK_TAB) {
        int current = GetDlgCtrlID(window) - FIRST_EDIT_ID;
        int direction = 1;
        if (GetKeyState(VK_SHIFT) < 0) {
            direction = -1;
        }
        int next = current;
        for (int step = 0; step < CAMPUS_FORM_FIELDS; step++) {
            next += direction;
            if (next < 0) {
                next = CAMPUS_FORM_FIELDS - 1;
            }
            if (next >= CAMPUS_FORM_FIELDS) {
                next = 0;
            }
            if (form->inputs[next] && IsWindowVisible(form->inputs[next])) {
                SetFocus(form->inputs[next]);
                SendMessageW(form->inputs[next], EM_SETSEL, 0, -1);
                break;
            }
        }
        return 0;
    }
    if (form && message == WM_KEYDOWN && wParam == VK_RETURN) {
        /* 直接记录按回车的输入框下标，-1 表示还没有回车事件。 */
        InterlockedExchange(&form->submitted, GetDlgCtrlID(window) - FIRST_EDIT_ID);
        return 0;
    }
    if (message == WM_CHAR && (wParam == L'\t' || wParam == L'\r' || wParam == L'\n')) {
        return 0;
    }
    if (previous != NULL) {
        return CallWindowProcW(previous, window, message, wParam, lParam);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

typedef struct {
    const CampusField *fields;
    int count;
} FormLayout;

/* 原生输入框在 EasyX 的窗口线程上创建，中文输入法和复制粘贴交给 Windows。
   本模块不增加事件循环；页面切换通过同步消息创建/销毁子控件。 */
static LRESULT CALLBACK formWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    CampusForm *form = (CampusForm *)GetPropW(window, FORM_PROPERTY);
    if (form == NULL) {
        return DefWindowProcW(window, message, wParam, lParam);
    }
    if (message == WM_CLOSE) {
        InterlockedExchange(&form->closeRequested, 1);
        return 0;
    }
    if (message == FORM_FOCUS) {
        int field = (int)wParam;
        if (field >= 0 && field < CAMPUS_FORM_FIELDS && form->inputs[field]) {
            SetFocus(form->inputs[field]);
        }
        return 0;
    }
    if (message == FORM_MESSAGE) {
        const FormLayout *layout = (const FormLayout *)lParam;
        bool ok = true;
        for (int i = 0; i < CAMPUS_FORM_FIELDS; ++i) {
            if (form->inputs[i]) {
                DestroyWindow(form->inputs[i]);
            }
            form->inputs[i] = NULL;
        }
        for (int i = 0; layout && i < layout->count; ++i) {
            const CampusField *field = &layout->fields[i];
            if (field->width <= 0 || field->height <= 0) {
                continue;
            }
            DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_LEFT;
            if (field->multiline) {
                style |= ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL;
            } else {
                style |= ES_AUTOHSCROLL;
            }
            if (field->password) {
                style |= ES_PASSWORD;
            }
            form->inputs[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", style, field->x,
                field->y, field->width, field->height, window, (HMENU)(INT_PTR)(FIRST_EDIT_ID + i),
                GetModuleHandleW(NULL), NULL);
            if (!form->inputs[i]) {
                ok = false;
                continue;
            }
            WNDPROC previous = (WNDPROC)GetWindowLongPtrW(form->inputs[i], GWLP_WNDPROC);
            if (!SetPropW(form->inputs[i], EDIT_PROPERTY, (HANDLE)previous) ||
                !SetWindowLongPtrW(form->inputs[i], GWLP_WNDPROC, (LONG_PTR)editWindowProc)) {
                DestroyWindow(form->inputs[i]);
                form->inputs[i] = NULL;
                ok = false;
                continue;
            }
            SendMessageW(form->inputs[i], WM_SETFONT, (WPARAM)form->font, TRUE);
            SendMessageW(form->inputs[i], EM_SETLIMITTEXT, 99, 0);
        }
        if (layout && layout->count > 0 && form->inputs[0]) {
            SetFocus(form->inputs[0]);
        }
        return ok;
    }
    if (message == WM_COMMAND && HIWORD(wParam) == EN_CHANGE) {
        InterlockedExchange(&form->changed, 1);
        return 0;
    }
    if (message == WM_CTLCOLOREDIT || message == WM_CTLCOLORSTATIC) {
        SetTextColor((HDC)wParam, RGB(32, 55, 47));
        SetBkColor((HDC)wParam, RGB(255, 255, 255));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }
    return CallWindowProcW(form->previous, window, message, wParam, lParam);
}

bool initCampusForm(CampusForm *form, HWND window) {
    if (!form || !IsWindow(window)) {
        return false;
    }
    memset(form, 0, sizeof(*form));
    form->submitted = -1;
    form->window = window;
    form->font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
        L"Microsoft YaHei");
    if (!form->font || !SetPropW(window, FORM_PROPERTY, form)) {
        if (form->font) {
            DeleteObject(form->font);
        }
        return false;
    }
    form->previous = (WNDPROC)GetWindowLongPtrW(window, GWLP_WNDPROC);
    if (!form->previous || !SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)formWindowProc)) {
        RemovePropW(window, FORM_PROPERTY);
        DeleteObject(form->font);
        return false;
    }
    SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | WS_CLIPCHILDREN);
    return true;
}

bool showCampusForm(CampusForm *form, const CampusField *fields, int count) {
    FormLayout layout = {fields, count};
    if (!form || !fields || count < 1 || count > CAMPUS_FORM_FIELDS) {
        return false;
    }
    return SendMessageW(form->window, FORM_MESSAGE, 0, (LPARAM)&layout) != 0;
}

void hideCampusForm(CampusForm *form) {
    if (form && IsWindow(form->window)) {
        SendMessageW(form->window, FORM_MESSAGE, 0, 0);
    }
}

void destroyCampusForm(CampusForm *form) {
    if (!form) {
        return;
    }
    if (IsWindow(form->window)) {
        hideCampusForm(form);
        SetWindowLongPtrW(form->window, GWLP_WNDPROC, (LONG_PTR)form->previous);
        RemovePropW(form->window, FORM_PROPERTY);
    }
    if (form->font) {
        DeleteObject(form->font);
    }
    memset(form, 0, sizeof(*form));
}

/* 只有原生输入框内部使用宽字符串，页面统一读写 char。 */
static bool formText(const char *text, wchar_t wide[FORM_TEXT_CAPACITY]) {
    return text && MultiByteToWideChar(
                       CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, FORM_TEXT_CAPACITY) > 0;
}

bool getCampusField(CampusForm *form, int field, char *text, int capacity) {
    if (!text || capacity < 1) {
        return false;
    }
    text[0] = '\0';
    if (!form || field < 0 || field >= CAMPUS_FORM_FIELDS || !form->inputs[field] ||
        GetWindowTextLengthW(form->inputs[field]) >= FORM_TEXT_CAPACITY) {
        return false;
    }
    wchar_t wide[FORM_TEXT_CAPACITY] = {0};
    GetWindowTextW(form->inputs[field], wide, FORM_TEXT_CAPACITY);
    int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, NULL, 0, NULL, NULL);
    bool ok = bytes > 0 && bytes <= capacity &&
              WideCharToMultiByte(
                  CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, text, capacity, NULL, NULL) > 0;
    SecureZeroMemory(wide, sizeof(wide));
    return ok;
}

void setCampusField(CampusForm *form, int field, const char *text) {
    wchar_t wide[FORM_TEXT_CAPACITY];
    if (form && field >= 0 && field < CAMPUS_FORM_FIELDS && form->inputs[field] &&
        formText(text, wide)) {
        SetWindowTextW(form->inputs[field], wide);
    }
}

void focusCampusField(CampusForm *form, int field) {
    if (form && field >= 0 && field < CAMPUS_FORM_FIELDS && form->inputs[field]) {
        SendMessageW(form->window, FORM_FOCUS, (WPARAM)field, 0);
    }
}

void showCampusField(CampusForm *form, int field, bool visible) {
    if (form && field >= 0 && field < CAMPUS_FORM_FIELDS && form->inputs[field]) {
        if (visible) {
            ShowWindow(form->inputs[field], SW_SHOW);
        } else {
            ShowWindow(form->inputs[field], SW_HIDE);
        }
    }
}

void setCampusPasswordVisible(CampusForm *form, int field, bool visible) {
    if (form && field >= 0 && field < CAMPUS_FORM_FIELDS && form->inputs[field]) {
        int passwordCharacter = L'●';
        if (visible) {
            passwordCharacter = 0;
        }
        SendMessageW(form->inputs[field], EM_SETPASSWORDCHAR, passwordCharacter, 0);
        InvalidateRect(form->inputs[field], NULL, TRUE);
    }
}

void setCampusFieldHint(CampusForm *form, int field, const char *text) {
    wchar_t wide[FORM_TEXT_CAPACITY];
    if (form && field >= 0 && field < CAMPUS_FORM_FIELDS && form->inputs[field] &&
        formText(text, wide)) {
        SendMessageW(form->inputs[field], EM_SETCUEBANNER, TRUE, (LPARAM)wide);
    }
}

/* InterlockedExchange 同时取走并重置标记，供窗口线程和主循环安全交换通知。 */
bool takeCampusFormChange(CampusForm *form) {
    if (form == NULL) {
        return false;
    }
    LONG changed = InterlockedExchange(&form->changed, 0);
    return changed != 0;
}

int takeCampusFormSubmit(CampusForm *form) {
    if (form == NULL || form->window == NULL) {
        return -1;
    }
    return (int)InterlockedExchange(&form->submitted, -1);
}

bool takeCampusCloseRequest(CampusForm *form) {
    if (form == NULL) {
        return false;
    }
    LONG closeRequested = InterlockedExchange(&form->closeRequested, 0);
    return closeRequested != 0;
}
