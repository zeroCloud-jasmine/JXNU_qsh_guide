#include "campus_gui_internal.h"
#include <ctype.h>  /* isspace：识别输入中的空白字符。 */
#include <errno.h>  /* 检查数字输入是否溢出。 */
#include <limits.h> /* INT_MIN、INT_MAX：整数范围。 */
#include <stdio.h>
#include <stdlib.h> /* strtol：读取并校验整数。 */
#include <string.h>

/* 管理员表单、地点与道路操作以及保存交互。 */

void adminMessage(GuiState *state, const char *message, bool error) {
    snprintf(state->adminMessage, sizeof(state->adminMessage), "%s", message);
    state->adminError = error;
    state->needsRedraw = true;
}

static CampusField inputField(int x, int y, int width, int height, bool password, bool multiline) {
    CampusField field = {x, y, width, height, password, multiline};
    return field;
}

static int nextAdminNum(const GuiState *state) {
    for (int num = 1; num <= MAX_POINTS + 1; ++num) {
        if (!pointByNum(state, num)) {
            return num;
        }
    }
    return 1;
}

static void rememberAdminPoint(GuiState *state) {
    if (!state->form.inputs[FIELD_NAME]) {
        return;
    }
    getCampusField(&state->form, FIELD_NUMBER, state->pointDraft.number, 100);
    getCampusField(
        &state->form, FIELD_NAME, state->pointDraft.name, sizeof(state->pointDraft.name));
    getCampusField(
        &state->form, FIELD_INTRO, state->pointDraft.intro, sizeof(state->pointDraft.intro));
}

void resetAdminPoint(GuiState *state) {
    memset(&state->pointDraft, 0, sizeof(state->pointDraft));
    state->pointDraft.ready = true;
    state->pointDraft.kind = POINT_LANDMARK;
    snprintf(state->pointDraft.number, 100, "%d", nextAdminNum(state));
}

static void showAdminPoint(GuiState *state) {
    setCampusField(&state->form, FIELD_NUMBER, state->pointDraft.number);
    setCampusField(&state->form, FIELD_NAME, state->pointDraft.name);
    setCampusField(&state->form, FIELD_INTRO, state->pointDraft.intro);
}

bool pendingAdminPoint(GuiState *state) {
    char number[32];
    rememberAdminPoint(state);
    if (!state->pointDraft.ready) {
        return false;
    }
    if (!state->pointDraft.editingNum) {
        return state->pointDraft.hasPosition || state->pointDraft.name[0] ||
               state->pointDraft.intro[0];
    }
    const Point *point = pointByNum(state, state->pointDraft.editingNum);
    if (!point) {
        return true;
    }
    snprintf(number, 32, "%d", point->num);
    return strcmp(number, state->pointDraft.number) != 0 ||
           strcmp(point->name, state->pointDraft.name) != 0 ||
           strcmp(point->intro, state->pointDraft.intro) != 0 || !state->pointDraft.hasPosition ||
           point->x != state->pointDraft.x || point->y != state->pointDraft.y ||
           getPointKind(state->service, point->num) != state->pointDraft.kind;
}

void configureAdminForm(GuiState *state) {
    CampusField fields[CAMPUS_FORM_FIELDS] = {0};
    int count, x = state->panelX + 20;
    rememberAdminPoint(state);
    hideCampusForm(&state->form);
    state->pickingPosition = false;
    if (state->page != PAGE_ADMIN) {
        return;
    }
    if (!isCampusAdmin(state->service)) {
        state->passwordVisible = false;
        count = 2;
        fields[FIELD_LOGIN_USER] = inputField(x, 202, 284, 36, false, false);
        fields[FIELD_LOGIN_PASSWORD] = inputField(x, 278, 284, 36, true, false);
    } else if (state->adminTab == ADMIN_LOCATIONS) {
        count = CAMPUS_FORM_FIELDS;
        fields[FIELD_NUMBER] = inputField(x, 225, 84, 34, false, false);
        fields[FIELD_NAME] = inputField(x, 294, 284, 34, false, false);
        fields[FIELD_INTRO] = inputField(x, 363, 284, 46, false, true);
    } else {
        count = CAMPUS_FORM_FIELDS;
        fields[FIELD_ROAD_START] = inputField(x, 225, 284, 34, false, false);
        fields[FIELD_ROAD_END] = inputField(x, 294, 284, 34, false, false);
        fields[FIELD_ROAD_VIA] = inputField(x, 363, 284, 34, false, false);
    }
    if (isCampusAdmin(state->service)) {
        fields[FIELD_SEARCH] = inputField(state->mapRect.left + 16, state->mapRect.top + 54,
            state->mapRect.right - state->mapRect.left - 32, 34, false, false);
        state->adminRoadFirst = 0;
        state->adminRoadSecond = 0;
        state->nextRoadField = FIELD_ROAD_START;
        state->adminDistance = -1;
        if (!state->pointDraft.ready) {
            resetAdminPoint(state);
        }
    }
    if (!showCampusForm(&state->form, fields, count)) {
        adminMessage(state, "输入框创建失败，请重新进入管理页。", true);
    }
    if (!isCampusAdmin(state->service)) {
        setCampusField(&state->form, FIELD_LOGIN_USER, "admin");
        setCampusFieldHint(&state->form, FIELD_LOGIN_PASSWORD, "密码");
        focusCampusField(&state->form, FIELD_LOGIN_PASSWORD);
    } else {
        setCampusField(&state->form, FIELD_SEARCH, state->adminSearch);
        setCampusFieldHint(&state->form, FIELD_SEARCH, "编号 / 名称");
        showCampusField(&state->form, FIELD_SEARCH, state->showAdminList);
        if (state->adminTab == ADMIN_LOCATIONS) {
            showAdminPoint(state);
        } else {
            SendMessageW(state->form.inputs[FIELD_ROAD_VIA], EM_SETLIMITTEXT, 1023, 0);
            setCampusFieldHint(&state->form, FIELD_ROAD_VIA, "途经节点编号");
            adminMessage(state, "途经节点用空格分隔。不同辅助点链表示不同道路。", false);
        }
    }
}

static bool adminMatches(const Point *point, const char *query) {
    char number[32];
    snprintf(number, 32, "%d", point->num);
    return query[0] == '\0' || strstr(point->name, query) != NULL || strstr(number, query) != NULL;
}

static int adminRows(const GuiState *state, AdminRow rows[ADMIN_MAX_ROWS]) {
    const CampusMap *map = getCampusMap(state->service);
    int indices[MAX_POINTS], count = 0;
    /* 排序下标而不搬动地点，避免破坏邻接矩阵和地点的对应关系。 */
    for (int i = 0; i < map->count; i++) {
        indices[i] = i;
    }
    for (int i = 0; i < map->count - 1; i++) {
        for (int j = i + 1; j < map->count; j++) {
            if (map->points[indices[i]].num > map->points[indices[j]].num) {
                int temp = indices[i];
                indices[i] = indices[j];
                indices[j] = temp;
            }
        }
    }
    for (int i = 0; i < map->count; ++i) {
        const Point *a = &map->points[indices[i]];
        if (state->adminTab == ADMIN_LOCATIONS) {
            if (adminMatches(a, state->adminSearch)) {
                rows[count].first = a->num;
                rows[count].second = 0;
                rows[count].meters = 0;
                ++count;
            }
        } else {
            for (int j = i + 1; j < map->count; ++j) {
                const Point *b = &map->points[indices[j]];
                int meters = map->road[indices[i]][indices[j]];
                if (meters > 0 &&
                    (adminMatches(a, state->adminSearch) || adminMatches(b, state->adminSearch))) {
                    rows[count].first = a->num;
                    rows[count].second = b->num;
                    rows[count].meters = meters;
                    ++count;
                }
            }
        }
    }
    return count;
}

static RECT adminListRect(const GuiState *state) {
    RECT r = state->mapRect;
    return box(r.left + 16, r.top + 122, r.right - r.left - 32, r.bottom - r.top - 164);
}

static RECT adminCheckRect(const GuiState *state) {
    return box(state->mapRect.left + 232, state->mapRect.top + 12, 100, 30);
}

void drawAdminViewButtons(GuiState *state) {
    RECT r = state->mapRect;
    const char *listTitle = "已有地点";
    if (state->adminTab == ADMIN_ROADS) {
        listTitle = "已有道路";
    }
    button(state, box(r.left + 16, r.top + 12, 100, 30), listTitle, state->showAdminList);
    button(state, box(r.left + 124, r.top + 12, 100, 30), "地图选点", !state->showAdminList);
    const char *checkTitle = "连通检查";
    if (state->checkingConnectivity) {
        checkTitle = "结束检查";
    }
    button(state, adminCheckRect(state), checkTitle, state->checkingConnectivity);
    char status[100];
    bool disconnected = false;
    if (state->pickingPosition) {
        snprintf(status, 100, "%s", "点击确定位置");
    } else if (!state->checkingConnectivity) {
        return;
    } else if (!getCampusMap(state->service)->count) {
        snprintf(status, 100, "%s", "暂无地点");
    } else if (state->connectivity.status != NAV_OK) {
        snprintf(status, 100, "%s", "连通检查失败");
    } else {
        int missing = 0;
        for (int i = 0; i < state->connectivity.count; ++i) {
            if (!state->connectivity.entries[i].reachable) {
                missing++;
            }
        }
        disconnected = missing > 0;
        if (missing) {
            snprintf(status, 100, "与 %d 号点未连通：%d 个节点（红色）",
                state->connectivity.startNum, missing);
        } else {
            snprintf(status, 100, "路网连通（%d 个节点）", state->connectivity.count);
        }
    }
    COLORREF statusColor = PRIMARY;
    if (disconnected) {
        statusColor = ORANGE;
    }
    textIn(box(r.left + 348, r.top + 12, r.right - r.left - 364, 30), status, 13, statusColor,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, false);
}

void drawAdminList(GuiState *state) {
    AdminRow rows[ADMIN_MAX_ROWS];
    int count = adminRows(state, rows);
    RECT r = state->mapRect, list = adminListRect(state);
    int visible = visibleRows(list, 38), width = list.right - list.left;
    char value[256];
    int maxScroll = 0;
    if (count > visible) {
        maxScroll = count - visible;
    }
    state->adminScroll = clampInt(state->adminScroll, 0, maxScroll);
    card(r, WHITE, 14);
    drawAdminViewButtons(state);
    card(box(list.left, r.top + 96, width, 26), LIGHT_BLUE, 6);
    const char *firstColumn = "编号 / 名称";
    const char *secondColumn = "类型 / 原图坐标";
    if (state->adminTab == ADMIN_ROADS) {
        firstColumn = "起点 → 终点";
        secondColumn = "距离（米）";
    }
    label(list.left + 10, r.top + 98, firstColumn, 14, PRIMARY, true);
    textIn(box(list.right - 180, r.top + 96, 168, 26), secondColumn, 14, PRIMARY,
        DT_RIGHT | DT_VCENTER | DT_SINGLELINE, true);
    for (int i = 0; i < visible && state->adminScroll + i < count; ++i) {
        const AdminRow *row = &rows[state->adminScroll + i];
        const Point *a = pointByNum(state, row->first);
        bool disconnected =
            adminNodeDisconnected(state, row->first) ||
            (state->adminTab == ADMIN_ROADS && adminNodeDisconnected(state, row->second));
        RECT item = box(list.left, list.top + i * 38, width, 36);
        bool selected;
        if (state->adminTab == ADMIN_LOCATIONS) {
            selected = row->first == state->pointDraft.editingNum;
        } else {
            /* 道路是双向的，两端的顺序不同也表示同一条道路。 */
            selected =
                (row->first == state->adminRoadFirst && row->second == state->adminRoadSecond) ||
                (row->second == state->adminRoadFirst && row->first == state->adminRoadSecond);
        }
        COLORREF background = WHITE;
        if (selected) {
            background = LIGHT_BLUE;
        } else if (inside(item, state->mouseX, state->mouseY)) {
            background = PAPER;
        }
        card(item, background, 6);
        COLORREF textColor = INK;
        COLORREF detailColor = MUTED;
        if (disconnected) {
            textColor = ORANGE;
            detailColor = ORANGE;
        }
        if (state->adminTab == ADMIN_LOCATIONS) {
            snprintf(value, sizeof(value), "%d · %s", a->num, a->name);
            textIn(box(item.left + 10, item.top, width - 200, 36), value, 15, textColor,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, selected);
            const char *kindName = "地点";
            if (getPointKind(state->service, a->num) == POINT_JUNCTION) {
                kindName = "辅助点";
            }
            snprintf(value, sizeof(value), "%s  (%d, %d)", kindName, a->x, a->y);
        } else {
            const Point *b = pointByNum(state, row->second);
            snprintf(value, sizeof(value), "%d %s → %d %s", a->num, a->name, b->num, b->name);
            textIn(box(item.left + 10, item.top, width - 100, 36), value, 14, textColor,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, selected);
            snprintf(value, 256, "%d 米", row->meters);
        }
        int metaWidth = 178;
        if (state->adminTab == ADMIN_ROADS) {
            metaWidth = 80;
        }
        textIn(box(item.right - metaWidth - 10, item.top, metaWidth, 36), value, 13, detailColor,
            DT_RIGHT | DT_VCENTER | DT_SINGLELINE, false);
    }
    if (!count) {
        textIn(list, "无匹配记录", 16, MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE, false);
    }
    scrollBar(list, count, visible, state->adminScroll);
    int firstRow = 0;
    int lastRow = state->adminScroll + visible;
    if (count > 0) {
        firstRow = state->adminScroll + 1;
    }
    if (lastRow > count) {
        lastRow = count;
    }
    snprintf(value, sizeof(value), "共 %d 条记录 · %d–%d", count, firstRow, lastRow);
    label(list.left + 6, r.bottom - 31, value, 13, MUTED, false);
}

static bool integerText(const char *value, int *number) {
    char *end;
    long parsed;
    errno = 0;
    /* end 指向数字后剩余的内容，用来拒绝“12abc”这类输入。 */
    parsed = strtol(value, &end, 10);
    if (end == value || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX) {
        return false;
    }
    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }
    *number = (int)parsed;
    return true;
}

static bool adminNumber(GuiState *state, int field, int *number) {
    char value[100];
    return getCampusField(&state->form, field, value, 100) && integerText(value, number);
}

/* 草稿可以暂存较长输入，提交到 Point 前按文件的字节上限检查。 */
static bool copyPointText(const char *text, char value[100]) {
    if (strlen(text) >= 100) {
        return false;
    }
    strcpy(value, text);
    return true;
}

void setAdminNumber(GuiState *state, int field, int number) {
    char value[32];
    snprintf(value, 32, "%d", number);
    setCampusField(&state->form, field, value);
}

void loadAdminPoint(GuiState *state, int num) {
    Point point;
    if (!getServicePoint(state->service, num, &point)) {
        adminMessage(state, "该地点编号不存在。", true);
        return;
    }
    state->pickingPosition = false;
    state->pointDraft.ready = true;
    state->pointDraft.hasPosition = true;
    state->pointDraft.x = point.x;
    state->pointDraft.y = point.y;
    snprintf(state->pointDraft.number, 100, "%d", point.num);
    strcpy(state->pointDraft.name, point.name);
    strcpy(state->pointDraft.intro, point.intro);
    showAdminPoint(state);
    state->selectedNum = num;
    state->pointDraft.editingNum = num;
    state->pointDraft.kind = getPointKind(state->service, num);
    adminMessage(state, "已读取地点信息。", false);
}

static void refreshAfterEdit(GuiState *state) {
    if (getPointKind(state->service, state->startNum) != POINT_LANDMARK) {
        state->startNum = 0;
    }
    if (getPointKind(state->service, state->endNum) != POINT_LANDMARK) {
        state->endNum = 0;
    }
    if (!pointByNum(state, state->selectedNum)) {
        state->selectedNum = 0;
    }
    state->hoverNum = 0;
    state->chooserOpen = 0;
    checkAdminConnectivity(state);
    computeRoute(state);
    adminMessage(state, "操作成功，修改尚未保存。", false);
}

/* 表单校验通过后才修改地图；写操作的登录权限仍由业务层检查。 */
static bool adminPointAction(GuiState *state, int action) {
    Point point = {0};
    int status;
    rememberAdminPoint(state);
    if (!integerText(state->pointDraft.number, &point.num) || point.num <= 0) {
        adminMessage(state, "地点编号必须为有效正整数。", true);
        return false;
    }
    if (action == ADMIN_READ) {
        loadAdminPoint(state, point.num);
        return !state->adminError;
    }
    if (action == ADMIN_UPDATE && state->pointDraft.editingNum != point.num) {
        adminMessage(state, "请先从列表选择或读取该编号，再修改地点信息。", true);
        return false;
    }
    if (action == ADMIN_DELETE) {
        char message[256];
        if (!getServicePoint(state->service, point.num, &point)) {
            adminMessage(state, "该地点编号不存在。", true);
            return false;
        }
        snprintf(message, 256, "删除 %d · %s 及其全部相连道路？", point.num, point.name);
        if (showMessage(state->window, message, "删除地点", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return false;
        }
        status = removeServiceLocation(state->service, point.num);
    } else {
        if (action == ADMIN_ADD && pointByNum(state, point.num)) {
            adminMessage(state, "编号已存在，请使用其他编号；修改已有地点请先读取。", true);
            return false;
        }
        point.x = state->pointDraft.x;
        point.y = state->pointDraft.y;
        if (!state->pointDraft.hasPosition || point.x < 0 || point.x >= CAMPUS_IMAGE_WIDTH ||
            point.y < 0 || point.y >= CAMPUS_IMAGE_HEIGHT) {
            adminMessage(state, "请先在地图上选择位置。", true);
            return false;
        }
        if (!copyPointText(state->pointDraft.name, point.name) ||
            !copyPointText(state->pointDraft.intro, point.intro)) {
            adminMessage(
                state, "名称、介绍各最多 99 个 UTF-8 字节（通常为 33 个汉字），请缩短文字。", true);
            return false;
        }
        if (!validatePoint(&point)) {
            adminMessage(state, "名称不能为空或全为空白；名称和介绍不能包含换行及控制字符。", true);
            return false;
        }
        if (action == ADMIN_ADD) {
            status = addServiceLocation(state->service, point, state->pointDraft.kind);
        } else {
            status = editServiceLocation(state->service, point.num, point, state->pointDraft.kind);
        }
    }
    if (status != SERVICE_OK) {
        adminMessage(state, "操作失败：地点不存在、编号重复或地点数量已达上限。", true);
        return false;
    }
    state->pickingPosition = false;
    if (action == ADMIN_DELETE) {
        resetAdminPoint(state);
        showAdminPoint(state);
    } else {
        /* 先记住已加入内存的编号。若写盘失败，重试时只保存，不重复新增。 */
        state->selectedNum = point.num;
        state->pointDraft.editingNum = point.num;
    }
    refreshAfterEdit(state);
    if (saveCampusService(state->service) != SERVICE_OK) {
        adminMessage(state, "写入文件失败，地点仍保留在内存中，请重试保存。", true);
        return false;
    }
    adminMessage(state, "", false);
    return true;
}

static bool saveAdminChanges(GuiState *state) {
    /* “保存”同时包含原生输入框中的草稿，不能只保存业务层的旧地图。 */
    if (pendingAdminPoint(state)) {
        if (state->pointDraft.editingNum != 0) {
            return adminPointAction(state, ADMIN_UPDATE);
        }
        return adminPointAction(state, ADMIN_ADD);
    }
    bool ok = saveCampusService(state->service) == SERVICE_OK;
    if (ok) {
        adminMessage(state, "", false);
    } else {
        adminMessage(state, "保存失败，内存修改仍保留。", true);
    }
    return ok;
}

/* 返回分隔符占用的字节数；中文逗号、分号、顿号和全角空格均占三个字节。 */
static int roadSeparator(const char *text) {
    if (isspace((unsigned char)*text) || *text == ',' || *text == ';') {
        return 1;
    }
    if (strncmp(text, "，", 3) == 0 || strncmp(text, "；", 3) == 0 || strncmp(text, "、", 3) == 0 ||
        strncmp(text, "　", 3) == 0) {
        return 3;
    }
    return 0;
}

static bool adminRoadChain(
    GuiState *state, int nums[MAX_POINTS], int *count, long long *total, bool *exists) {
    int last, used = 1;
    long long meters = 0;
    char via[4096], *cursor, *end;
    if (!adminNumber(state, FIELD_ROAD_START, &nums[0]) ||
        !adminNumber(state, FIELD_ROAD_END, &last) ||
        !getCampusField(&state->form, FIELD_ROAD_VIA, via, sizeof(via))) {
        return false;
    }
    cursor = via;
    while (*cursor) {
        int separator = roadSeparator(cursor);
        if (separator > 0) {
            cursor += separator;
            continue;
        }
        errno = 0;
        long num = strtol(cursor, &end, 10);
        if (end == cursor || errno == ERANGE || num <= 0 || num > INT_MAX ||
            (*end && !roadSeparator(end)) || used >= MAX_POINTS - 1) {
            return false;
        }
        nums[used] = (int)num;
        used++;
        cursor = end;
    }
    nums[used] = last;
    used++;
    *exists = true;
    for (int i = 0; i < used; ++i) {
        const Point *a = pointByNum(state, nums[i]);
        if (!a) {
            return false;
        }
        for (int j = 0; j < i; ++j) {
            if (nums[j] == nums[i]) {
                return false;
            }
        }
        if (i == 0) {
            continue;
        }
        const Point *b = pointByNum(state, nums[i - 1]);
        int segment = getRoadDistance(state->service, nums[i - 1], nums[i]);
        if (segment <= 0) {
            *exists = false;
            segment = estimateRoadMeters(a, b);
        }
        if (segment <= 0) {
            return false;
        }
        meters += segment;
    }
    *count = used;
    *total = meters;
    return true;
}

void updateAdminRoadPreview(GuiState *state) {
    int nums[MAX_POINTS], count;
    long long meters;
    bool exists;
    if (state->page != PAGE_ADMIN || !isCampusAdmin(state->service) ||
        state->adminTab != ADMIN_ROADS) {
        return;
    }
    state->adminDistance = -1;
    if (adminRoadChain(state, nums, &count, &meters, &exists)) {
        state->adminDistance = meters;
    }
    state->needsRedraw = true;
}

void adminRoadAction(GuiState *state, int action) {
    int nums[MAX_POINTS], count;
    long long meters;
    bool exists;
    int status;
    if (!adminRoadChain(state, nums, &count, &meters, &exists)) {
        adminMessage(state,
            "请填写有效起终点及途经节点编号；节点不能重复或重合。途经节点以空格分隔。", true);
        return;
    }
    state->adminDistance = meters;
    state->adminRoadFirst = nums[0];
    state->adminRoadSecond = nums[count - 1];
    state->nextRoadField = FIELD_ROAD_START;
    if (action == ADMIN_READ) {
        if (exists) {
            adminMessage(state, "所选路径的全部路段已存在。", false);
        } else {
            adminMessage(state,
                "路径含未连接路段，可点击新增。已有直接道路时，也可通过另一组辅助点新增不同走法。",
                false);
        }
        return;
    }
    if (action == ADMIN_DELETE) {
        char message[512];
        if (!exists) {
            adminMessage(state, "部分路段不存在，请检查途经节点或从列表选择一个路段。", true);
            return;
        }
        snprintf(message, sizeof(message),
            "删除 %d → %d 之间所选路径的 %d 个双向路段？\n共用这些路段的其他路线也会受影响。",
            nums[0], nums[count - 1], count - 1);
        if (showMessage(state->window, message, "删除道路", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        status = removeServiceRoadChain(state->service, nums, count);
    } else {
        if (action == ADMIN_ADD) {
            status = createServiceRoadChain(state->service, nums, count);
        } else {
            status = recalculateServiceRoadChain(state->service, nums, count);
        }
    }
    if (status != SERVICE_OK) {
        adminMessage(state,
            "操作失败：路段全部已存在、路径未连通或节点无效。另一条路请指定不同的辅助点。", true);
        return;
    }
    refreshAfterEdit(state);
    updateAdminRoadPreview(state);
}

static void submitAdminLogin(GuiState *state) {
    char user[100] = {0}, password[100] = {0};
    bool valid = getCampusField(&state->form, FIELD_LOGIN_USER, user, sizeof(user)) &&
                 getCampusField(&state->form, FIELD_LOGIN_PASSWORD, password, sizeof(password));
    bool success = valid && loginAdmin(state->service, user, password);
    SecureZeroMemory(password, sizeof(password));
    setCampusField(&state->form, FIELD_LOGIN_PASSWORD, "");
    if (success) {
        state->showAdminList = true;
        state->adminScroll = 0;
        configureAdminForm(state);
        adminMessage(state, "登录成功。", false);
    } else {
        state->passwordVisible = false;
        setCampusPasswordVisible(&state->form, FIELD_LOGIN_PASSWORD, false);
        focusCampusField(&state->form, FIELD_LOGIN_PASSWORD);
        adminMessage(state, "账号或密码错误，请重新输入。", true);
    }
}

void drawAdminPanel(GuiState *state) {
    int x = state->panelX;
    bool loggedIn = isCampusAdmin(state->service);
    COLORREF messageColor = MUTED;
    if (state->adminError) {
        messageColor = ORANGE;
    }
    card(box(x, 80, 324, state->height - 96), WHITE, 4);
    if (!loggedIn) {
        label(x + 20, 121, "管理员登录", 20, INK, true);
        label(x + 20, 175, "账号", 15, INK, false);
        label(x + 20, 251, "密码", 15, INK, false);
        const char *passwordAction = "显示密码";
        if (state->passwordVisible) {
            passwordAction = "隐藏密码";
        }
        button(state, box(x + 220, 246, 84, 26), passwordAction, false);
        button(state, box(x + 20, 335, 284, 38), "登录", true);
        textIn(
            box(x + 20, 397, 284, 100), state->adminMessage, 14, messageColor, DT_WORDBREAK, false);
        return;
    }
    label(x + 20, 121, "地图管理", 20, INK, true);
    button(state, box(x + 242, 118, 62, 28), "退出", false);
    button(state, box(x + 20, 159, 138, 32), "地点管理", state->adminTab == ADMIN_LOCATIONS);
    button(state, box(x + 166, 159, 138, 32), "道路管理", state->adminTab == ADMIN_ROADS);
    if (state->adminTab == ADMIN_LOCATIONS) {
        label(x + 20, 204, "编号", 14, INK, false);
        label(x + 114, 204, "位置", 14, INK, false);
        const char *positionAction = "地图选位置";
        if (state->pickingPosition) {
            positionAction = "取消选点";
        } else if (state->pointDraft.hasPosition) {
            positionAction = "重新选位置";
        }
        button(state, box(x + 114, 225, 190, 34), positionAction, state->pickingPosition);
        label(x + 20, 270, "名称", 14, INK, false);
        label(x + 20, 339, "介绍", 14, INK, false);
        button(
            state, box(x + 20, 418, 138, 28), "校园地点", state->pointDraft.kind == POINT_LANDMARK);
        button(state, box(x + 166, 418, 138, 28), "道路辅助点",
            state->pointDraft.kind == POINT_JUNCTION);
    } else {
        label(x + 20, 204, "起点编号", 14, INK, false);
        label(x + 20, 270, "终点编号", 14, INK, false);
        label(x + 20, 339, "途经节点（空格分隔，可留空）", 14, INK, false);
        char distance[64];
        if (state->adminDistance >= 0) {
            snprintf(distance, sizeof(distance), "距离：%lld 米", state->adminDistance);
        } else {
            strcpy(distance, "距离：—");
        }
        label(x + 20, 418, distance, 17, INK, false);
    }
    const char locationActions[ADMIN_ACTION_COUNT][32] = {
        "新增地点", "修改地点", "读取地点", "删除地点"};
    const char roadActions[ADMIN_ACTION_COUNT][32] = {
        "新增道路", "重算距离", "查询道路", "删除道路"};
    /* 四个按钮按两行两列排列，顺序与点击处理保持一致。 */
    for (int action = 0; action < ADMIN_ACTION_COUNT; action++) {
        const char *title = locationActions[action];
        if (state->adminTab == ADMIN_ROADS) {
            title = roadActions[action];
        }
        int column = action % 2;
        int row = action / 2;
        button(state, box(x + 20 + column * 146, 462 + row * 46, 138, 34), title, false);
    }
    textIn(box(x + 20, 560, 284, state->height - 680), state->adminMessage, 14, messageColor,
        DT_WORDBREAK, false);
    const char *saveStatus = "已保存";
    COLORREF saveColor = PRIMARY;
    if (hasCampusChanges(state->service) || pendingAdminPoint(state)) {
        saveStatus = "未保存";
        saveColor = ORANGE;
    }
    label(x + 20, state->height - 111, saveStatus, 14, saveColor, false);
    button(state, box(x + 20, state->height - 78, 284, 38), "保存修改", true);
}

void handleAdminPanelClick(GuiState *state, int x, int y) {
    int panelX = state->panelX;
    if (!isCampusAdmin(state->service)) {
        if (inside(box(panelX + 20, 335, 284, 38), x, y)) {
            submitAdminLogin(state);
        }
        if (inside(box(panelX + 220, 246, 84, 26), x, y)) {
            state->passwordVisible = !state->passwordVisible;
            setCampusPasswordVisible(&state->form, FIELD_LOGIN_PASSWORD, state->passwordVisible);
        }
        return;
    }
    if (inside(box(panelX + 242, 118, 62, 28), x, y)) {
        if (hasCampusChanges(state->service) || pendingAdminPoint(state)) {
            adminMessage(state, "请先保存修改，再退出登录。", true);
            return;
        }
        state->pointDraft.ready = false;
        state->checkingConnectivity = false;
        checkAdminConnectivity(state);
        logoutAdmin(state->service);
        adminMessage(state, "", false);
        configureAdminForm(state);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        if (inside(box(panelX + 20 + i * 146, 159, 138, 32), x, y)) {
            if (state->adminTab == i) {
                return;
            }
            state->adminScroll = 0;
            state->selectedNum = 0;
            state->adminTab = i;
            adminMessage(state, "", false);
            configureAdminForm(state);
            return;
        }
    }
    if (state->adminTab == ADMIN_LOCATIONS && inside(box(panelX + 114, 225, 190, 34), x, y)) {
        state->pickingPosition = !state->pickingPosition;
        if (state->pickingPosition) {
            state->showAdminList = false;
            state->chooserOpen = 0;
            state->hoverNum = 0;
            showCampusField(&state->form, FIELD_SEARCH, false);
        }
        adminMessage(state, "", false);
        return;
    }
    if (state->adminTab == ADMIN_LOCATIONS) {
        for (int i = 0; i < 2; ++i) {
            if (inside(box(panelX + 20 + i * 146, 418, 138, 28), x, y)) {
                state->pointDraft.kind = i;
            }
        }
    }
    for (int action = ADMIN_ADD; action < ADMIN_ACTION_COUNT; ++action) {
        if (inside(box(panelX + 20 + (action % 2) * 146, 462 + (action / 2) * 46, 138, 34), x, y)) {
            if (state->adminTab == ADMIN_LOCATIONS) {
                adminPointAction(state, action);
            } else {
                adminRoadAction(state, action);
            }
            return;
        }
    }
    if (inside(box(panelX + 20, state->height - 78, 284, 38), x, y)) {
        saveAdminChanges(state);
    }
}

bool confirmClose(GuiState *state) {
    int choice;
    if (!hasCampusChanges(state->service) && !pendingAdminPoint(state)) {
        return true;
    }
    choice = showMessage(state->window,
        "地图修改尚未保存。是否保存后退出？\n选择“否”将放弃本次未保存修改。", "未保存修改",
        MB_YESNOCANCEL | MB_ICONQUESTION);
    if (choice == IDCANCEL) {
        return false;
    }
    if (choice == IDNO) {
        return true;
    }
    if (saveAdminChanges(state)) {
        return true;
    }
    showMessage(state->window, state->adminMessage, "保存失败", MB_OK | MB_ICONERROR);
    return false;
}

bool handleAdminMapClick(GuiState *state, int x, int y) {
    RECT map = state->mapRect;
    if (inside(adminCheckRect(state), x, y)) {
        state->checkingConnectivity = !state->checkingConnectivity;
        checkAdminConnectivity(state);
        return true;
    }
    for (int view = 0; view < 2; ++view) {
        if (!inside(box(map.left + 16 + view * 108, map.top + 12, 100, 30), x, y)) {
            continue;
        }
        state->showAdminList = view == 0;
        state->pickingPosition = false;
        showCampusField(&state->form, FIELD_SEARCH, state->showAdminList);
        return true;
    }
    if (!state->showAdminList || !inside(map, x, y)) {
        return false;
    }

    RECT list = adminListRect(state);
    AdminRow rows[ADMIN_MAX_ROWS];
    int count = adminRows(state, rows);
    int row = (y - list.top) / 38;
    int index = row + state->adminScroll;
    if (!inside(list, x, y) || row >= visibleRows(list, 38) || index < 0 || index >= count) {
        return true;
    }

    if (state->adminTab == ADMIN_LOCATIONS) {
        selectPoint(state, rows[index].first);
    } else {
        setAdminNumber(state, FIELD_ROAD_START, rows[index].first);
        setAdminNumber(state, FIELD_ROAD_END, rows[index].second);
        setCampusField(&state->form, FIELD_ROAD_VIA, "");
        adminRoadAction(state, ADMIN_READ);
    }
    return true;
}

void processFormEvents(GuiState *state) {
    if (takeCampusFormChange(&state->form)) {
        char query[CAMPUS_INPUT_BYTES];
        if (state->page == PAGE_ADMIN && isCampusAdmin(state->service) &&
            getCampusField(&state->form, FIELD_SEARCH, query, sizeof(query)) &&
            strcmp(query, state->adminSearch) != 0) {
            strcpy(state->adminSearch, query);
            state->adminScroll = 0;
        }
        state->needsRedraw = true;
        updateAdminRoadPreview(state);
    }
    int submittedField = takeCampusFormSubmit(&state->form);
    if (state->page != PAGE_ADMIN || submittedField < 0) {
        return;
    }
    if (!isCampusAdmin(state->service)) {
        submitAdminLogin(state);
    } else if (state->adminTab == ADMIN_LOCATIONS && submittedField == FIELD_NUMBER) {
        adminPointAction(state, ADMIN_READ);
    } else if (state->adminTab == ADMIN_ROADS && submittedField <= FIELD_ROAD_VIA) {
        adminRoadAction(state, ADMIN_READ);
    }
}
