#pragma once
#include <stdbool.h>
#include <stddef.h>  /* C 中 wchar_t 的类型定义。 */
#include <windows.h> /* Windows 窗口、输入框和消息接口。 */

#define CAMPUS_FORM_FIELDS 6

typedef struct {
    int x, y, width, height;
    bool password, multiline;
} CampusField;

typedef struct {
    HWND window;                     /* 主窗口句柄，可理解为 Windows 提供的窗口标识。 */
    HWND inputs[CAMPUS_FORM_FIELDS]; /* 每个输入框也有自己的窗口句柄。 */
    HFONT font;                      /* 输入框字体的句柄。 */
    WNDPROC previous;                /* 原窗口消息处理函数，销毁表单时恢复。 */
    /* 窗口线程记录通知，主事件循环取走后再处理业务。 */
    volatile LONG closeRequested;
    volatile LONG changed, submitted;
} CampusForm;

#ifdef __cplusplus
extern "C" {
#endif

bool initCampusForm(CampusForm *form, HWND window);
bool showCampusForm(CampusForm *form, const CampusField *fields, int count);
void hideCampusForm(CampusForm *form);
void destroyCampusForm(CampusForm *form);
bool getCampusField(CampusForm *form, int field, wchar_t *text, int capacity);
void setCampusField(CampusForm *form, int field, const wchar_t *text);
void focusCampusField(CampusForm *form, int field);
void showCampusField(CampusForm *form, int field, bool visible);
void setCampusPasswordVisible(CampusForm *form, int field, bool visible);
void setCampusFieldHint(CampusForm *form, int field, const wchar_t *text);
bool takeCampusFormChange(CampusForm *form);
/* 返回提交的输入框下标；没有回车事件时返回 -1。 */
int takeCampusFormSubmit(CampusForm *form);
bool takeCampusCloseRequest(CampusForm *form);

#ifdef __cplusplus
}
#endif
