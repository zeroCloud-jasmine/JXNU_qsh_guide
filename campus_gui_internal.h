#pragma once

/* 仅供三个 EasyX 界面文件使用，业务与算法模块不包含此文件。 */
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#include "campus_gui.h"
#include "campus_form.h"
#pragma warning(push)
#pragma warning(disable : 4201) /* EasyX SDK 使用匿名结构和联合。 */
#include <easyx.h>              /* EasyX 的绘图、图片和鼠标消息。 */
#pragma warning(pop)
#include <errno.h>  /* 检查数字输入是否溢出。 */
#include <limits.h> /* INT_MIN、INT_MAX：整数范围。 */
#include <math.h>   /* lround 等坐标计算函数。 */
#include <stdio.h>  /* 格式化文字。 */
#include <wchar.h>  /* wchar_t 对应的宽字符串处理函数。 */
#include <wctype.h> /* 判断宽字符是否为空白。 */

extern "C" {
#include "campus_service.h"
#include "campus_navigation.h"
}

static const COLORREF INK = RGB(31, 42, 57);
static const COLORREF MUTED = RGB(113, 125, 142);
static const COLORREF PRIMARY = RGB(45, 109, 233);
static const COLORREF LIGHT_BLUE = RGB(237, 243, 253);
static const COLORREF PAPER = RGB(242, 244, 247);
static const COLORREF EDGE = RGB(221, 227, 235);
static const COLORREF ORANGE = RGB(221, 76, 73);
static const COLORREF START_COLOR = RGB(33, 154, 103);
static const COLORREF HEADER = RGB(16, 47, 80);

#define PAGE_ROUTE 0
#define PAGE_ADMIN 1

#define ADMIN_LOCATIONS 0
#define ADMIN_ROADS 1

#define ADMIN_ADD 0
#define ADMIN_UPDATE 1
#define ADMIN_READ 2
#define ADMIN_DELETE 3
#define ADMIN_ACTION_COUNT 4

/* 原生输入框的编号：地点和道路共用前三个槽位，搜索框固定为第六个。 */
#define FIELD_NUMBER 0
#define FIELD_ROAD_START 0
#define FIELD_ROAD_END 1
#define FIELD_ROAD_VIA 2
#define FIELD_NAME 3
#define FIELD_INTRO 4
#define FIELD_SEARCH 5
#define FIELD_LOGIN_USER 0
#define FIELD_LOGIN_PASSWORD 1

typedef struct {
    wchar_t number[100], name[100], intro[100]; /* 窗口输入的宽字符串，提交时转为 UTF-8。 */
    int x, y, editingNum;
    int kind;
    bool ready, hasPosition;
} AdminPointDraft;

typedef struct {
    CampusService *service;
    IMAGE *mapImage;
    IMAGE *logoImage;
    HWND window;               /* Windows 窗口句柄，用来指定操作哪个窗口。 */
    int width, height, panelX; /* panelX 是右侧操作栏的左边界。 */
    RECT mapRect;
    double scale, fitScale, originX, originY; /* 原图像素到窗口坐标的比例与偏移。 */
    /* 保存地点编号，避免删点补位后持有失效的数组下标。 */
    int startNum, endNum, selectedNum, hoverNum, activeField;
    bool chooserOpen;
    int listScroll;
    int page;
    int mouseX, mouseY, downX, downY, lastX, lastY;
    bool mouseDown, dragged;
    bool needsRedraw; /* 仅控制界面重绘；保存状态由 CampusService 管理。 */
    int travelMode;
    RouteOptions routeOptions;
    int routeIndex; /* 当前高亮路线在 routeOptions 中的位置，不另存一份路线。 */
    AllDistancesResult connectivity;
    CampusForm form;
    int adminTab;
    AdminPointDraft pointDraft; /* 页面切换时保留尚未提交的地点输入。 */
    wchar_t adminMessage[256];
    bool adminError;
    bool showAdminList, passwordVisible, pickingPosition, checkingConnectivity;
    int adminScroll, adminRoadFirst, adminRoadSecond, adminRoadEnd;
    int adminDistance;
    wchar_t adminSearch[100];
} GuiState;

typedef struct {
    int first, second, meters;
} AdminRow;

#define ADMIN_MAX_ROWS (MAX_POINTS * (MAX_POINTS - 1) / 2)

/* 通用绘制、坐标换算及窗口交互。 */
RECT box(int x, int y, int width, int height);
bool inside(RECT r, int x, int y);
int clampInt(int value, int low, int high);
void label(int x, int y, const wchar_t *value, int size, COLORREF color, bool bold);
void textIn(RECT r, const wchar_t *value, int size, COLORREF color, UINT format, bool bold);
void utf8Text(const char *value, wchar_t out[256]);
void card(RECT r, COLORREF color, int radius);
void button(GuiState *state, RECT r, const wchar_t *value, bool selected);
RECT moduleRect(const GuiState *state, int page);
RECT resetRect(const GuiState *state);
void scrollBar(RECT area, int total, int shown, int offset);
const Point *pointByNum(const GuiState *state, int num);
POINT screenPoint(const GuiState *state, const Point *point);
bool imagePoint(const GuiState *state, int x, int y, POINT *point);
void constrainMap(GuiState *state);
void fitMap(GuiState *state);
bool isMapControl(const GuiState *state, int x, int y);
void handleClick(GuiState *state, int x, int y);
void handleWindowMessage(GuiState *state, const ExMessage *m);

/* 路线、距离查询和连通性检查。 */
void computeRoute(GuiState *state);
void checkAdminConnectivity(GuiState *state);
bool adminNodeDisconnected(const GuiState *state, int num);
void selectPoint(GuiState *state, int num);
RECT listRect(const GuiState *state);
RECT routeChoiceRect(const GuiState *state, int index);
int visibleRows(RECT r, int rowHeight);
void drawRoutePanel(GuiState *state);
bool handleEndpointClick(GuiState *state, int x, int y);
bool handleRouteOptionsClick(GuiState *state, int x, int y);

/* 管理员页面与表单操作。 */
void adminMessage(GuiState *state, const wchar_t *message, bool error);
void resetAdminPoint(GuiState *state);
bool pendingAdminPoint(GuiState *state);
void configureAdminForm(GuiState *state);
int adminRows(const GuiState *state, AdminRow rows[ADMIN_MAX_ROWS]);
RECT adminCheckRect(const GuiState *state);
void drawAdminViewButtons(GuiState *state);
void drawAdminList(GuiState *state);
bool adminNumber(GuiState *state, int field, int *number);
bool adminUtf8(GuiState *state, int field, char value[100]);
void setAdminNumber(GuiState *state, int field, int number);
void loadAdminPoint(GuiState *state, int num);
bool adminPointAction(GuiState *state, int action);
bool adminRoadChain(GuiState *state, int nums[MAX_POINTS], int *count, int *total, bool *exists);
void updateAdminRoadPreview(GuiState *state);
void adminRoadAction(GuiState *state, int action);
void submitAdminLogin(GuiState *state);
void drawAdminPanel(GuiState *state);
void handleAdminPanelClick(GuiState *state, int x, int y);
bool confirmClose(GuiState *state);
bool handleAdminMapClick(GuiState *state, int x, int y);
void processFormEvents(GuiState *state);
