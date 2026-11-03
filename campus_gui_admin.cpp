#include "campus_gui_internal.h"

/* 管理员表单、地点与道路操作以及保存交互。 */

void adminMessage(GuiState *state, const wchar_t *message, bool error) {
    wcscpy_s(state->adminMessage, 256, message);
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
    getCampusField(&state->form, FIELD_NAME, state->pointDraft.name, 100);
    getCampusField(&state->form, FIELD_INTRO, state->pointDraft.intro, 100);
}

void resetAdminPoint(GuiState *state) {
    memset(&state->pointDraft, 0, sizeof(state->pointDraft));
    state->pointDraft.ready = true;
    state->pointDraft.kind = POINT_LANDMARK;
    swprintf_s(state->pointDraft.number, 100, L"%d", nextAdminNum(state));
}

static void showAdminPoint(GuiState *state) {
    setCampusField(&state->form, FIELD_NUMBER, state->pointDraft.number);
    setCampusField(&state->form, FIELD_NAME, state->pointDraft.name);
    setCampusField(&state->form, FIELD_INTRO, state->pointDraft.intro);
}

bool pendingAdminPoint(GuiState *state) {
    wchar_t number[32], name[256], intro[256];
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
    swprintf_s(number, 32, L"%d", point->num);
    utf8Text(point->name, name);
    utf8Text(point->intro, intro);
    return wcscmp(number, state->pointDraft.number) != 0 ||
           wcscmp(name, state->pointDraft.name) != 0 ||
           wcscmp(intro, state->pointDraft.intro) != 0 || !state->pointDraft.hasPosition ||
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
        state->adminRoadFirst = state->adminRoadSecond = state->adminRoadEnd = 0;
        state->adminDistance = -1;
        if (!state->pointDraft.ready) {
            resetAdminPoint(state);
        }
    }
    if (!showCampusForm(&state->form, fields, count)) {
        adminMessage(state, L"输入框创建失败，请重新进入管理页。", true);
    }
    if (!isCampusAdmin(state->service)) {
        setCampusField(&state->form, FIELD_LOGIN_USER, L"admin");
        setCampusFieldHint(&state->form, FIELD_LOGIN_PASSWORD, L"密码");
        focusCampusField(&state->form, FIELD_LOGIN_PASSWORD);
    } else {
        setCampusField(&state->form, FIELD_SEARCH, state->adminSearch);
        setCampusFieldHint(&state->form, FIELD_SEARCH, L"编号 / 名称");
        showCampusField(&state->form, FIELD_SEARCH, state->showAdminList);
        if (state->adminTab == ADMIN_LOCATIONS) {
            showAdminPoint(state);
        } else {
            SendMessageW(state->form.inputs[FIELD_ROAD_VIA], EM_SETLIMITTEXT, 1023, 0);
            setCampusFieldHint(&state->form, FIELD_ROAD_VIA, L"途经节点编号");
            adminMessage(state, L"途经节点用空格分隔。不同辅助点链表示不同道路。", false);
        }
    }
}

static bool adminMatches(const Point *point, const wchar_t *query) {
    wchar_t name[256], number[32];
    utf8Text(point->name, name);
    swprintf_s(number, 32, L"%d", point->num);
    return query[0] == L'\0' || wcsstr(name, query) != NULL || wcsstr(number, query) != NULL;
}

int adminRows(const GuiState *state, AdminRow rows[ADMIN_MAX_ROWS]) {
    const CampusMap *map = getCampusMap(state->service);
    int indices[MAX_POINTS], count = 0;
    for (int i = 0; i < map->count; ++i) {
        int j = i;
        while (j > 0 && map->points[indices[j - 1]].num > map->points[i].num) {
            indices[j] = indices[j - 1];
            --j;
        }
        indices[j] = i;
    }
    for (int i = 0; i < map->count; ++i) {
        const Point *a = &map->points[indices[i]];
        if (state->adminTab == ADMIN_LOCATIONS) {
            if (adminMatches(a, state->adminSearch)) {
                rows[count].first = a->num;
                rows[count].second = rows[count].meters = 0;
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

RECT adminCheckRect(const GuiState *state) {
    return box(state->mapRect.left + 232, state->mapRect.top + 12, 100, 30);
}

void drawAdminViewButtons(GuiState *state) {
    RECT r = state->mapRect;
    button(state, box(r.left + 16, r.top + 12, 100, 30),
        state->adminTab == ADMIN_LOCATIONS ? L"已有地点" : L"已有道路", state->showAdminList);
    button(state, box(r.left + 124, r.top + 12, 100, 30), L"地图选点", !state->showAdminList);
    button(state, adminCheckRect(state), state->checkingConnectivity ? L"结束检查" : L"连通检查",
        state->checkingConnectivity);
    wchar_t status[100];
    bool disconnected = false;
    if (state->pickingPosition) {
        wcscpy_s(status, 100, L"点击确定位置");
    } else if (!state->checkingConnectivity) {
        return;
    } else if (!getCampusMap(state->service)->count) {
        wcscpy_s(status, 100, L"暂无地点");
    } else if (state->connectivity.status != NAV_OK) {
        wcscpy_s(status, 100, L"连通检查失败");
    } else {
        int missing = 0;
        for (int i = 0; i < state->connectivity.count; ++i) {
            if (!state->connectivity.entries[i].reachable) {
                missing++;
            }
        }
        disconnected = missing > 0;
        if (missing) {
            swprintf_s(status, 100, L"与 %d 号点未连通：%d 个节点（红色）",
                state->connectivity.startNum, missing);
        } else {
            swprintf_s(status, 100, L"路网连通（%d 个节点）", state->connectivity.count);
        }
    }
    textIn(box(r.left + 348, r.top + 12, r.right - r.left - 364, 30), status, 13,
        disconnected ? ORANGE : PRIMARY, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
        false);
}

void drawAdminList(GuiState *state) {
    AdminRow rows[ADMIN_MAX_ROWS];
    int count = adminRows(state, rows);
    RECT r = state->mapRect, list = adminListRect(state);
    int visible = visibleRows(list, 38), width = list.right - list.left;
    wchar_t value[256], name[256];
    state->adminScroll = clampInt(state->adminScroll, 0, count > visible ? count - visible : 0);
    card(r, WHITE, 14);
    drawAdminViewButtons(state);
    card(box(list.left, r.top + 96, width, 26), LIGHT_BLUE, 6);
    label(list.left + 10, r.top + 98,
        state->adminTab == ADMIN_LOCATIONS ? L"编号 / 名称" : L"起点 → 终点", 14, PRIMARY, true);
    textIn(box(list.right - 180, r.top + 96, 168, 26),
        state->adminTab == ADMIN_LOCATIONS ? L"类型 / 原图坐标" : L"距离（米）", 14, PRIMARY,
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
        utf8Text(a->name, name);
        if (state->adminTab == ADMIN_LOCATIONS) {
            swprintf_s(value, 256, L"%d · %ls", a->num, name);
            textIn(box(item.left + 10, item.top, width - 200, 36), value, 15,
                disconnected ? ORANGE : INK, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                selected);
            swprintf_s(value, 256, L"%ls  (%d, %d)",
                getPointKind(state->service, a->num) == POINT_JUNCTION ? L"辅助点" : L"地点", a->x,
                a->y);
        } else {
            wchar_t other[256];
            utf8Text(pointByNum(state, row->second)->name, other);
            swprintf_s(value, 256, L"%d %ls → %d %ls", a->num, name, row->second, other);
            textIn(box(item.left + 10, item.top, width - 100, 36), value, 14,
                disconnected ? ORANGE : INK, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                selected);
            swprintf_s(value, 256, L"%d 米", row->meters);
        }
        int metaWidth = state->adminTab == ADMIN_LOCATIONS ? 178 : 80;
        textIn(box(item.right - metaWidth - 10, item.top, metaWidth, 36), value, 13,
            disconnected ? ORANGE : MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, false);
    }
    if (!count) {
        textIn(list, L"无匹配记录", 16, MUTED, DT_CENTER | DT_VCENTER | DT_SINGLELINE, false);
    }
    scrollBar(list, count, visible, state->adminScroll);
    swprintf_s(value, 256, L"共 %d 条记录 · %d–%d", count, count ? state->adminScroll + 1 : 0,
        count < state->adminScroll + visible ? count : state->adminScroll + visible);
    label(list.left + 6, r.bottom - 31, value, 13, MUTED, false);
}

static bool integerText(const wchar_t *value, int *number) {
    wchar_t *end;
    long parsed;
    errno = 0;
    parsed = wcstol(value, &end, 10);
    if (end == value || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX) {
        return false;
    }
    while (iswspace(*end)) {
        ++end;
    }
    if (*end != L'\0') {
        return false;
    }
    *number = (int)parsed;
    return true;
}

bool adminNumber(GuiState *state, int field, int *number) {
    wchar_t value[100];
    return getCampusField(&state->form, field, value, 100) && integerText(value, number);
}

static bool utf8Value(const wchar_t *wide, char value[100]) {
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, value, 100, NULL, NULL) !=
           0;
}

bool adminUtf8(GuiState *state, int field, char value[100]) {
    wchar_t wide[100];
    if (!getCampusField(&state->form, field, wide, 100)) {
        return false;
    }
    bool ok = utf8Value(wide, value);
    SecureZeroMemory(wide, sizeof(wide));
    return ok;
}

void setAdminNumber(GuiState *state, int field, int number) {
    wchar_t value[32];
    swprintf_s(value, 32, L"%d", number);
    setCampusField(&state->form, field, value);
}

void loadAdminPoint(GuiState *state, int num) {
    Point point;
    if (!getServicePoint(state->service, num, &point)) {
        adminMessage(state, L"该地点编号不存在。", true);
        return;
    }
    state->pickingPosition = false;
    state->pointDraft.ready = state->pointDraft.hasPosition = true;
    state->pointDraft.x = point.x;
    state->pointDraft.y = point.y;
    swprintf_s(state->pointDraft.number, 100, L"%d", point.num);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, point.name, -1, state->pointDraft.name, 100);
    MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, point.intro, -1, state->pointDraft.intro, 100);
    showAdminPoint(state);
    state->selectedNum = num;
    state->pointDraft.editingNum = num;
    state->pointDraft.kind = getPointKind(state->service, num);
    adminMessage(state, L"已读取地点信息。", false);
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
    adminMessage(state, L"操作成功，修改尚未保存。", false);
}

/* 表单校验通过后才修改地图；写操作的登录权限仍由业务层检查。 */
bool adminPointAction(GuiState *state, int action) {
    Point point = {0};
    int status;
    rememberAdminPoint(state);
    if (!integerText(state->pointDraft.number, &point.num) || point.num <= 0) {
        adminMessage(state, L"地点编号必须为有效正整数。", true);
        return false;
    }
    if (action == ADMIN_READ) {
        loadAdminPoint(state, point.num);
        return !state->adminError;
    }
    if (action == ADMIN_UPDATE && state->pointDraft.editingNum != point.num) {
        adminMessage(state, L"请先从列表选择或读取该编号，再修改地点信息。", true);
        return false;
    }
    if (action == ADMIN_DELETE) {
        wchar_t name[256], message[256];
        if (!getServicePoint(state->service, point.num, &point)) {
            adminMessage(state, L"该地点编号不存在。", true);
            return false;
        }
        utf8Text(point.name, name);
        swprintf_s(message, 256, L"删除 %d · %ls 及其全部相连道路？", point.num, name);
        if (MessageBoxW(state->window, message, L"删除地点", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return false;
        }
        status = removeServiceLocation(state->service, point.num);
    } else {
        if (action == ADMIN_ADD && pointByNum(state, point.num)) {
            adminMessage(state, L"编号已存在，请使用其他编号；修改已有地点请先读取。", true);
            return false;
        }
        point.x = state->pointDraft.x;
        point.y = state->pointDraft.y;
        if (!state->pointDraft.hasPosition || point.x < 0 || point.x >= CAMPUS_IMAGE_WIDTH ||
            point.y < 0 || point.y >= CAMPUS_IMAGE_HEIGHT) {
            adminMessage(state, L"请先在地图上选择位置。", true);
            return false;
        }
        if (!utf8Value(state->pointDraft.name, point.name) ||
            !utf8Value(state->pointDraft.intro, point.intro)) {
            adminMessage(state,
                L"名称、介绍各最多 99 个 UTF-8 字节（通常为 33 个汉字），请缩短文字。", true);
            return false;
        }
        if (!validatePoint(&point)) {
            adminMessage(
                state, L"名称不能为空或全为空白；名称和介绍不能包含换行及控制字符。", true);
            return false;
        }
        if (action == ADMIN_ADD) {
            status = addServiceLocation(state->service, point, state->pointDraft.kind);
        } else {
            status = editServiceLocation(state->service, point.num, point, state->pointDraft.kind);
        }
    }
    if (status != SERVICE_OK) {
        adminMessage(state, L"操作失败：地点不存在、编号重复或地点数量已达上限。", true);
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
        adminMessage(state, L"写入文件失败，地点仍保留在内存中，请重试保存。", true);
        return false;
    }
    adminMessage(state, L"", false);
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
    adminMessage(state, ok ? L"" : L"保存失败，内存修改仍保留。", !ok);
    return ok;
}

static bool roadSeparator(wchar_t ch) {
    return iswspace(ch) || ch == L',' || ch == L'，' || ch == L';' || ch == L'；' || ch == L'、';
}

bool adminRoadChain(GuiState *state, int nums[MAX_POINTS], int *count, int *total, bool *exists) {
    int last, used = 1, meters = 0;
    wchar_t via[1024], *cursor, *end;
    const CampusMap *map = getCampusMap(state->service);
    if (!adminNumber(state, FIELD_ROAD_START, &nums[0]) ||
        !adminNumber(state, FIELD_ROAD_END, &last) ||
        !getCampusField(&state->form, FIELD_ROAD_VIA, via, 1024)) {
        return false;
    }
    cursor = via;
    while (*cursor) {
        while (roadSeparator(*cursor)) {
            ++cursor;
        }
        if (!*cursor) {
            break;
        }
        errno = 0;
        long num = wcstol(cursor, &end, 10);
        if (end == cursor || errno == ERANGE || num <= 0 || num > INT_MAX ||
            (*end && !roadSeparator(*end)) || used >= MAX_POINTS - 1) {
            return false;
        }
        nums[used++] = (int)num;
        cursor = end;
    }
    nums[used++] = last;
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
        int segment = estimateRoadMeters(a, b);
        if (segment <= 0) {
            return false;
        }
        meters += segment;
        if (map->road[a - map->points][b - map->points] <= 0) {
            *exists = false;
        }
    }
    *count = used;
    *total = meters;
    return true;
}

void updateAdminRoadPreview(GuiState *state) {
    int nums[MAX_POINTS], count, meters;
    bool exists;
    if (state->page != PAGE_ADMIN || !isCampusAdmin(state->service) ||
        state->adminTab != ADMIN_ROADS) {
        return;
    }
    state->adminDistance = adminRoadChain(state, nums, &count, &meters, &exists) ? meters : -1;
    state->needsRedraw = true;
}

void adminRoadAction(GuiState *state, int action) {
    int nums[MAX_POINTS], count, meters;
    bool exists;
    int status;
    if (!adminRoadChain(state, nums, &count, &meters, &exists)) {
        adminMessage(state,
            L"请填写有效起终点及途经节点编号；节点不能重复或重合。途经节点以空格分隔。", true);
        return;
    }
    updateAdminRoadPreview(state);
    state->adminRoadFirst = nums[0];
    state->adminRoadSecond = nums[count - 1];
    state->adminRoadEnd = 0;
    if (action == ADMIN_READ) {
        adminMessage(state,
            exists ? L"所选路径的全部路段已存在。"
                   : L"路径含未连接路段，可点击新增。已有直接道路时，也可通过另一组辅助点"
                     L"新增不同走法。",
            false);
        return;
    }
    if (action == ADMIN_DELETE) {
        wchar_t message[128];
        if (!exists) {
            adminMessage(state, L"部分路段不存在，请检查途经节点或从列表选择一个路段。", true);
            return;
        }
        swprintf_s(message, 128,
            L"删除 %d → %d 之间所选路径的 %d 个双向路段？\n共用这些路段的其他路线也会受影响。",
            nums[0], nums[count - 1], count - 1);
        if (MessageBoxW(state->window, message, L"删除道路", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        status = removeServiceRoadChain(state->service, nums, count);
    } else {
        status = action == ADMIN_ADD ? createServiceRoadChain(state->service, nums, count)
                                     : recalculateServiceRoadChain(state->service, nums, count);
    }
    if (status != SERVICE_OK) {
        adminMessage(state,
            L"操作失败：路段全部已存在、路径未连通或节点无效。另一条路请指定不同的辅助点。", true);
        return;
    }
    refreshAfterEdit(state);
}

void submitAdminLogin(GuiState *state) {
    char user[100] = {0}, password[100] = {0};
    bool valid = adminUtf8(state, FIELD_LOGIN_USER, user) &&
                 adminUtf8(state, FIELD_LOGIN_PASSWORD, password);
    bool success = valid && loginAdmin(state->service, user, password);
    SecureZeroMemory(password, sizeof(password));
    setCampusField(&state->form, FIELD_LOGIN_PASSWORD, L"");
    if (success) {
        state->showAdminList = true;
        state->adminScroll = 0;
        configureAdminForm(state);
        adminMessage(state, L"登录成功。", false);
    } else {
        state->passwordVisible = false;
        setCampusPasswordVisible(&state->form, FIELD_LOGIN_PASSWORD, false);
        focusCampusField(&state->form, FIELD_LOGIN_PASSWORD);
        adminMessage(state, L"账号或密码错误，请重新输入。", true);
    }
}

void drawAdminPanel(GuiState *state) {
    int x = state->panelX;
    bool loggedIn = isCampusAdmin(state->service);
    card(box(x, 80, 324, state->height - 96), WHITE, 4);
    label(x + 20, 121, loggedIn ? L"地图管理" : L"管理员登录", 20, INK, true);
    if (!loggedIn) {
        label(x + 20, 175, L"账号", 15, INK, false);
        label(x + 20, 251, L"密码", 15, INK, false);
        button(state, box(x + 220, 246, 84, 26), state->passwordVisible ? L"隐藏密码" : L"显示密码",
            false);
        button(state, box(x + 20, 335, 284, 38), L"登录", true);
        textIn(box(x + 20, 397, 284, 100), state->adminMessage, 14,
            state->adminError ? ORANGE : MUTED, DT_WORDBREAK, false);
        return;
    }
    button(state, box(x + 242, 118, 62, 28), L"退出", false);
    button(state, box(x + 20, 159, 138, 32), L"地点管理", state->adminTab == ADMIN_LOCATIONS);
    button(state, box(x + 166, 159, 138, 32), L"道路管理", state->adminTab == ADMIN_ROADS);
    if (state->adminTab == ADMIN_LOCATIONS) {
        label(x + 20, 204, L"编号", 14, INK, false);
        label(x + 114, 204, L"位置", 14, INK, false);
        button(state, box(x + 114, 225, 190, 34),
            state->pickingPosition          ? L"取消选点"
            : state->pointDraft.hasPosition ? L"重新选位置"
                                            : L"地图选位置",
            state->pickingPosition);
        label(x + 20, 270, L"名称", 14, INK, false);
        label(x + 20, 339, L"介绍", 14, INK, false);
        button(state, box(x + 20, 418, 138, 28), L"校园地点",
            state->pointDraft.kind == POINT_LANDMARK);
        button(state, box(x + 166, 418, 138, 28), L"道路辅助点",
            state->pointDraft.kind == POINT_JUNCTION);
    } else {
        label(x + 20, 204, L"起点编号", 14, INK, false);
        label(x + 20, 270, L"终点编号", 14, INK, false);
        label(x + 20, 339, L"途经节点（空格分隔，可留空）", 14, INK, false);
        wchar_t distance[64];
        if (state->adminDistance >= 0) {
            swprintf_s(distance, 64, L"距离：%d 米", state->adminDistance);
        } else {
            wcscpy_s(distance, 64, L"距离：—");
        }
        label(x + 20, 418, distance, 17, INK, false);
    }
    button(state, box(x + 20, 462, 138, 34),
        state->adminTab == ADMIN_LOCATIONS ? L"新增地点" : L"新增道路", false);
    button(state, box(x + 166, 462, 138, 34),
        state->adminTab == ADMIN_LOCATIONS ? L"修改地点" : L"重算距离", false);
    button(state, box(x + 20, 508, 138, 34),
        state->adminTab == ADMIN_LOCATIONS ? L"读取地点" : L"查询道路", false);
    button(state, box(x + 166, 508, 138, 34),
        state->adminTab == ADMIN_LOCATIONS ? L"删除地点" : L"删除道路", false);
    textIn(box(x + 20, 560, 284, state->height - 680), state->adminMessage, 14,
        state->adminError ? ORANGE : MUTED, DT_WORDBREAK, false);
    bool unsaved = hasCampusChanges(state->service) || pendingAdminPoint(state);
    label(x + 20, state->height - 111, unsaved ? L"未保存" : L"已保存", 14,
        unsaved ? ORANGE : PRIMARY, false);
    button(state, box(x + 20, state->height - 78, 284, 38), L"保存修改", true);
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
            adminMessage(state, L"请先保存修改，再退出登录。", true);
            return;
        }
        state->pointDraft.ready = false;
        state->checkingConnectivity = false;
        checkAdminConnectivity(state);
        logoutAdmin(state->service);
        adminMessage(state, L"", false);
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
            adminMessage(state, L"", false);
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
        adminMessage(state, L"", false);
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
    choice = MessageBoxW(state->window,
        L"地图修改尚未保存。是否保存后退出？\n选择“否”将放弃本次未保存修改。", L"未保存修改",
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
    MessageBoxW(state->window, state->adminMessage, L"保存失败", MB_OK | MB_ICONERROR);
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
        setCampusField(&state->form, FIELD_ROAD_VIA, L"");
        adminRoadAction(state, ADMIN_READ);
    }
    return true;
}

void processFormEvents(GuiState *state) {
    if (takeCampusFormChange(&state->form)) {
        wchar_t query[100];
        if (state->page == PAGE_ADMIN && isCampusAdmin(state->service) &&
            getCampusField(&state->form, FIELD_SEARCH, query, 100) &&
            wcscmp(query, state->adminSearch) != 0) {
            wcscpy_s(state->adminSearch, 100, query);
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
