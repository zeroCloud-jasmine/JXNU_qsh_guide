#include "campus_gui_internal.h"
#include <stdio.h>

/* 两点间的候选路线、交通方式和管理员连通检查。 */

static const int CHOOSER_TOP = 306;

static void selectRouteOption(GuiState *state, int index) {
    state->needsRedraw = true;
    if (state->routeOptions.status != NAV_OK || index < 0 || index >= state->routeOptions.count) {
        return;
    }
    state->routeIndex = index;
}

void computeRoute(GuiState *state) {
    state->routeOptions = initRouteOptions();
    state->routeIndex = 0;
    if (state->startNum && state->endNum) {
        state->routeOptions =
            findRecommendedRoutes(state->startNum, state->endNum, getCampusMap(state->service));
    }
    selectRouteOption(state, 0);
}

/* 复用单源最短距离的可达标记，从最小编号节点检查整个路网（包含辅助点）。 */
void checkAdminConnectivity(GuiState *state) {
    const CampusMap *map = getCampusMap(state->service);
    state->connectivity = initAllDistancesResult();
    if (!state->checkingConnectivity || !isCampusAdmin(state->service) || !map->count) {
        return;
    }
    int start = map->points[0].num;
    for (int i = 1; i < map->count; ++i) {
        if (map->points[i].num < start) {
            start = map->points[i].num;
        }
    }
    state->connectivity = findAllShortestDistances(start, map);
}

bool adminNodeDisconnected(const GuiState *state, int num) {
    if (!state->checkingConnectivity || state->connectivity.status != NAV_OK) {
        return false;
    }
    for (int i = 0; i < state->connectivity.count; ++i) {
        if (state->connectivity.entries[i].pointNum == num) {
            return !state->connectivity.entries[i].reachable;
        }
    }
    return false;
}

void selectPoint(GuiState *state, int num) {
    if (state->page == PAGE_ADMIN) {
        if (!isCampusAdmin(state->service)) {
            return;
        }
        if (state->adminTab == ADMIN_LOCATIONS) {
            if (pendingAdminPoint(state)) {
                adminMessage(state, "请先保存当前地点，或点击“清空”重新选择。", true);
            } else {
                loadAdminPoint(state, num);
            }
        } else {
            bool choosingStart = state->nextRoadField == FIELD_ROAD_START;
            if (choosingStart) {
                setCampusField(&state->form, FIELD_ROAD_VIA, "");
            }
            setAdminNumber(state, state->nextRoadField, num);
            if (choosingStart) {
                state->adminRoadFirst = num;
                state->nextRoadField = FIELD_ROAD_END;
            } else {
                state->adminRoadSecond = num;
                state->nextRoadField = FIELD_ROAD_START;
            }
            updateAdminRoadPreview(state);
            if (choosingStart) {
                adminMessage(state, "起点已选择。", false);
            } else {
                adminRoadAction(state, ADMIN_READ);
            }
        }
        return;
    }
    state->selectedNum = num;
    if (state->activeField == 0) {
        state->startNum = num;
        state->activeField = 1;
    } else {
        state->endNum = num;
    }
    state->chooserOpen = 0;
    computeRoute(state);
}

static int landmarkList(const GuiState *state, int nums[MAX_POINTS]) {
    const CampusMap *map = getCampusMap(state->service);
    int count = 0;
    /* 先收集地点编号，再从小到大排序。 */
    for (int i = 0; i < map->count; i++) {
        int num = map->points[i].num;
        if (getPointKind(state->service, num) == POINT_LANDMARK) {
            nums[count] = num;
            count++;
        }
    }
    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            if (nums[i] > nums[j]) {
                int temp = nums[i];
                nums[i] = nums[j];
                nums[j] = temp;
            }
        }
    }
    return count;
}

static RECT fieldRect(const GuiState *state, int field) {
    return box(state->panelX + 20, 159 + field * 66, 284, 54);
}

static RECT listRect(const GuiState *state) {
    return box(state->panelX + 16, CHOOSER_TOP + 41, 292, state->height - CHOOSER_TOP - 103);
}

static RECT routeChoiceRect(const GuiState *state, int index) {
    return box(state->panelX + 20, 400 + index * 64, 284, 56);
}

static int visibleRows(RECT r, int rowHeight) {
    return (r.bottom - r.top) / rowHeight;
}

static int detailTop(const GuiState *state) {
    if (state->routeOptions.count > 0) {
        return 418 + state->routeOptions.count * 64;
    }
    if (state->startNum && state->endNum) {
        return 482;
    }
    return 400;
}

static void drawField(GuiState *state, int field) {
    RECT r = fieldRect(state, field);
    int number = state->startNum;
    const char *name = "起点";
    COLORREF markerColor = START_COLOR;
    if (field == 1) {
        number = state->endNum;
        name = "终点";
        markerColor = ORANGE;
    }
    const Point *point = pointByNum(state, number);
    COLORREF textColor = MUTED;
    if (point != NULL) {
        name = point->name;
        textColor = INK;
    }
    COLORREF borderColor = EDGE;
    if (state->activeField == field) {
        borderColor = PRIMARY;
    }
    card(r, PAPER, 4);
    setlinecolor(borderColor);
    setlinestyle(PS_SOLID, 1);
    roundrect(r.left, r.top, r.right, r.bottom, 4, 4);
    setfillcolor(markerColor);
    solidcircle(r.left + 16, r.top + 27, 4);
    textIn(box(r.left + 40, r.top, 210, 54), name, 17, textColor,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, point != NULL);
    setlinecolor(MUTED);
    setlinestyle(PS_SOLID, 1);
    line(r.right - 24, r.top + 24, r.right - 20, r.top + 28);
    line(r.right - 20, r.top + 28, r.right - 16, r.top + 24);
}

static void drawChooser(GuiState *state) {
    RECT list = listRect(state);
    int nums[MAX_POINTS], count = landmarkList(state, nums);
    int rows = visibleRows(list, 38), i;
    char value[256];
    int maxScroll = 0;
    if (count > rows) {
        maxScroll = count - rows;
    }
    state->listScroll = clampInt(state->listScroll, 0, maxScroll);
    card(box(state->panelX, CHOOSER_TOP, 324, state->height - CHOOSER_TOP - 24), WHITE, 14);
    const char *title = "选择起点";
    if (state->activeField == 1) {
        title = "选择终点";
    }
    label(state->panelX + 20, CHOOSER_TOP + 12, title, 16, PRIMARY, true);
    for (i = 0; i < rows && i + state->listScroll < count; ++i) {
        int num = nums[i + state->listScroll];
        RECT row = box(list.left, list.top + i * 38, 288, 36);
        if (inside(row, state->mouseX, state->mouseY)) {
            card(row, LIGHT_BLUE, 6);
        }
        const Point *point = pointByNum(state, num);
        snprintf(value, sizeof(value), "%02d   %s", num, point->name);
        textIn(box(row.left + 10, row.top, 268, 36), value, 15, INK,
            DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, false);
    }
    scrollBar(list, count, rows, state->listScroll);
}

static void drawDetails(GuiState *state) {
    int top = detailTop(state);
    const Point *selected = pointByNum(state, state->selectedNum);
    if (!selected || getPointKind(state->service, selected->num) != POINT_LANDMARK) {
        return;
    }
    card(box(state->panelX, top, 324, state->height - top - 24), WHITE, 14);
    textIn(box(state->panelX + 20, top + 14, 284, 30), selected->name, 17, INK,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, true);
    const char *intro = selected->intro;
    if (intro[0] == '\0') {
        intro = "该地点暂无介绍。";
    }
    textIn(box(state->panelX + 20, top + 52, 284, state->height - top - 92), intro, 14, MUTED,
        DT_WORDBREAK, false);
}

static void drawRouteChoices(GuiState *state) {
    for (int i = 0; i < state->routeOptions.count; i++) {
        RECT row = routeChoiceRect(state, i);
        bool selected = state->routeIndex == i;
        COLORREF background = WHITE;
        if (selected) {
            background = LIGHT_BLUE;
        } else if (inside(row, state->mouseX, state->mouseY)) {
            background = PAPER;
        }
        card(row, background, 4);
        setlinestyle(PS_SOLID, 1);
        COLORREF borderColor = EDGE;
        COLORREF titleColor = INK;
        if (selected) {
            borderColor = PRIMARY;
            titleColor = PRIMARY;
        }
        setlinecolor(borderColor);
        roundrect(row.left, row.top, row.right, row.bottom, 4, 4);
        char title[32], value[256];
        snprintf(title, 32, "路线 %d", i + 1);
        textIn(box(row.left + 12, row.top + 5, 86, 24), title, 15, titleColor,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE, selected);
        if (i == 0) {
            label(row.left + 94, row.top + 9, "最短", 12, MUTED, false);
        }
        if (selected) {
            setfillcolor(PRIMARY);
            solidcircle(row.right - 18, row.top + 17, 4);
        }
        const RouteResult *route = &state->routeOptions.routes[i];
        double seconds = estimateTravelTime(route->totalMeters, state->travelMode);
        snprintf(value, 256, "%lld 米  ·  预计 %.1f 分钟", route->totalMeters, seconds / 60);
        textIn(box(row.left + 12, row.top + 29, 260, 22), value, 14, MUTED,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, false);
    }
}

void drawRoutePanel(GuiState *state) {
    int x = state->panelX;
    card(box(x, 80, 324, detailTop(state) - 98), WHITE, 4);
    label(x + 20, 121, "路线规划", 20, INK, true);
    button(state, box(x + 254, 118, 50, 28), "交换", false);
    drawField(state, 0);
    drawField(state, 1);
    button(state, box(x + 20, 335, 88, 38), "步行", state->travelMode == TRAVEL_WALKING);
    button(state, box(x + 118, 335, 88, 38), "自行车", state->travelMode == TRAVEL_BICYCLE);
    button(state, box(x + 216, 335, 88, 38), "电动车", state->travelMode == TRAVEL_ELECTRIC_BIKE);
    if (state->routeOptions.status == NAV_OK) {
        drawRouteChoices(state);
    } else if (state->routeOptions.status == NAV_UNREACHABLE) {
        label(x + 20, 407, "两点不可达", 20, ORANGE, true);
    } else if (state->startNum && state->endNum) {
        label(x + 20, 410, "路线计算失败", 20, ORANGE, true);
    }
    drawDetails(state);
    if (state->chooserOpen) {
        drawChooser(state);
    }
}

bool handleEndpointClick(GuiState *state, int x, int y) {
    for (int field = 0; field < 2; ++field) {
        if (!inside(fieldRect(state, field), x, y)) {
            continue;
        }
        state->activeField = field;
        state->chooserOpen = true;
        state->listScroll = 0;
        return true;
    }
    if (state->page == PAGE_ROUTE && inside(box(state->panelX + 254, 118, 50, 28), x, y)) {
        int previousStart = state->startNum;
        state->startNum = state->endNum;
        state->endNum = previousStart;
        state->chooserOpen = false;
        computeRoute(state);
        return true;
    }
    if (!state->chooserOpen ||
        !inside(box(state->panelX, CHOOSER_TOP, 324, state->height - CHOOSER_TOP - 24), x, y)) {
        return false;
    }

    RECT list = listRect(state);
    int numbers[MAX_POINTS];
    int count = landmarkList(state, numbers);
    int row = (y - list.top) / 38;
    int index = row + state->listScroll;
    if (inside(list, x, y) && row < visibleRows(list, 38) && index < count) {
        selectPoint(state, numbers[index]);
    }
    return true;
}

bool handleRouteOptionsClick(GuiState *state, int x, int y) {
    for (int mode = TRAVEL_WALKING; mode <= TRAVEL_ELECTRIC_BIKE; ++mode) {
        if (!inside(box(state->panelX + 20 + mode * 98, 335, 88, 38), x, y)) {
            continue;
        }
        state->travelMode = mode;
        /* 换交通方式只换算时间，保留当前选择的路线，不重新生成候选。 */
        selectRouteOption(state, state->routeIndex);
        return true;
    }
    for (int i = 0; i < state->routeOptions.count; i++) {
        if (inside(routeChoiceRect(state, i), x, y)) {
            selectRouteOption(state, i);
            return true;
        }
    }
    return false;
}
