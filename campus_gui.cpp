#include "campus_gui_internal.h"

/* 地图、通用绘制和唯一窗口事件循环。 */

RECT box(int x, int y, int width, int height) {
    RECT r = {x, y, x + width, y + height};
    return r;
}

bool inside(RECT r, int x, int y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

int clampInt(int value, int low, int high) {
    if (value < low) {
        return low;
    }
    return value > high ? high : value;
}

static void font(int size, bool bold) {
    LOGFONT f = {0};
    f.lfHeight = -size;
    f.lfWeight = bold ? FW_SEMIBOLD : FW_NORMAL;
    f.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(f.lfFaceName, LF_FACESIZE, L"Microsoft YaHei");
    settextstyle(&f);
    setbkmode(TRANSPARENT);
}

void label(int x, int y, const wchar_t *value, int size, COLORREF color, bool bold) {
    font(size, bold);
    settextcolor(color);
    outtextxy(x, y, value);
}

void textIn(RECT r, const wchar_t *value, int size, COLORREF color, UINT format, bool bold) {
    font(size, bold);
    settextcolor(color);
    drawtext(value, &r, format | DT_NOPREFIX);
}

/* 地点数据用 char 保存 UTF-8；绘图前在这里转成宽字符串，L"..." 是宽字符串字面量。 */
void utf8Text(const char *value, wchar_t out[256]) {
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, out, 256) == 0) {
        wcscpy_s(out, 256, L"文字读取失败");
    }
}

void card(RECT r, COLORREF color, int radius) {
    setfillcolor(color);
    if (radius > 6) {
        radius = 6;
    }
    solidroundrect(r.left, r.top, r.right, r.bottom, radius, radius);
}

void button(GuiState *state, RECT r, const wchar_t *value, bool selected) {
    bool hover = inside(r, state->mouseX, state->mouseY);
    COLORREF background = WHITE;
    if (selected) {
        background = LIGHT_BLUE;
    } else if (hover) {
        background = PAPER;
    }
    card(r, background, 4);
    setlinestyle(PS_SOLID, 1);
    setlinecolor(selected ? PRIMARY : EDGE);
    roundrect(r.left, r.top, r.right, r.bottom, 4, 4);
    textIn(
        r, value, 14, selected ? PRIMARY : INK, DT_CENTER | DT_VCENTER | DT_SINGLELINE, selected);
}

RECT moduleRect(const GuiState *state, int page) {
    const int offsets[] = {244, 146}, widths[] = {80, 64};
    return box(state->width - 16 - offsets[page], 20, widths[page], 32);
}

RECT resetRect(const GuiState *state) {
    return box(state->width - 90, 20, 74, 32);
}

static void headerButton(GuiState *state, RECT r, const wchar_t *title, bool selected) {
    card(r, selected || inside(r, state->mouseX, state->mouseY) ? RGB(36, 78, 119) : HEADER, 4);
    textIn(r, title, 14, WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE, selected);
    if (selected) {
        setlinecolor(RGB(133, 190, 255));
        setlinestyle(PS_SOLID, 2);
        line(r.left + 16, r.bottom - 2, r.right - 16, r.bottom - 2);
    }
}

void scrollBar(RECT area, int total, int shown, int offset) {
    if (total <= shown || shown <= 0) {
        return;
    }
    int height = area.bottom - area.top;
    int thumb = clampInt(height * shown / total, 24, height);
    int y = area.top + (height - thumb) * offset / (total - shown);
    card(box(area.right + 3, area.top, 3, height), PAPER, 3);
    card(box(area.right + 3, y, 3, thumb), RGB(184, 194, 207), 3);
}

static bool exeFilePath(const wchar_t *relative, wchar_t path[MAX_PATH]) {
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    wchar_t *slash;
    if (n == 0 || n >= MAX_PATH) {
        return false;
    }
    slash = wcsrchr(path, L'\\');
    if (slash == NULL) {
        return false;
    }
    slash[1] = L'\0';
    return wcscat_s(path, MAX_PATH, relative) == 0;
}

const Point *pointByNum(const GuiState *state, int num) {
    const CampusMap *map = getCampusMap(state->service);
    int i;
    for (i = 0; i < map->count; ++i) {
        if (map->points[i].num == num) {
            return &map->points[i];
        }
    }
    return NULL;
}

/* 绘制、鼠标命中、缩放锚点全部使用同一个原图坐标变换。 */
POINT screenPoint(const GuiState *state, const Point *point) {
    POINT p;
    p.x = (LONG)lround(state->originX + point->x * state->scale);
    p.y = (LONG)lround(state->originY + point->y * state->scale);
    return p;
}

bool imagePoint(const GuiState *state, int x, int y, POINT *point) {
    double imageX, imageY;
    if (!inside(state->mapRect, x, y) || state->scale <= 0) {
        return false;
    }
    imageX = (x - state->originX) / state->scale;
    imageY = (y - state->originY) / state->scale;
    if (imageX < 0 || imageX >= CAMPUS_IMAGE_WIDTH || imageY < 0 || imageY >= CAMPUS_IMAGE_HEIGHT) {
        return false;
    }
    point->x = clampInt((int)lround(imageX), 0, CAMPUS_IMAGE_WIDTH - 1);
    point->y = clampInt((int)lround(imageY), 0, CAMPUS_IMAGE_HEIGHT - 1);
    return true;
}

void constrainMap(GuiState *state) {
    double width = CAMPUS_IMAGE_WIDTH * state->scale;
    double height = CAMPUS_IMAGE_HEIGHT * state->scale;
    double viewWidth = state->mapRect.right - state->mapRect.left;
    double viewHeight = state->mapRect.bottom - state->mapRect.top;
    if (width <= viewWidth) {
        state->originX = state->mapRect.left + (viewWidth - width) / 2;
    } else {
        state->originX =
            fmax(state->mapRect.right - width, fmin(state->mapRect.left, state->originX));
    }
    if (height <= viewHeight) {
        state->originY = state->mapRect.top + (viewHeight - height) / 2;
    } else {
        state->originY =
            fmax(state->mapRect.bottom - height, fmin(state->mapRect.top, state->originY));
    }
}

void fitMap(GuiState *state) {
    state->scale = state->fitScale =
        fmin((double)(state->mapRect.right - state->mapRect.left) / CAMPUS_IMAGE_WIDTH,
            (double)(state->mapRect.bottom - state->mapRect.top) / CAMPUS_IMAGE_HEIGHT);
    constrainMap(state);
}

static void zoomMap(GuiState *state, double factor, int x, int y) {
    double imageX = (x - state->originX) / state->scale;
    double imageY = (y - state->originY) / state->scale;
    state->scale = fmax(state->fitScale, fmin(state->fitScale * 4, state->scale * factor));
    state->originX = x - imageX * state->scale;
    state->originY = y - imageY * state->scale;
    constrainMap(state);
}

static int hitPoint(const GuiState *state, int x, int y) {
    const CampusMap *map = getCampusMap(state->service);
    int i, result = 0;
    long best = 15 * 15 + 1;
    if (!inside(state->mapRect, x, y)) {
        return 0;
    }
    for (i = 0; i < map->count; ++i) {
        POINT p;
        long distance;
        if (getPointKind(state->service, map->points[i].num) != POINT_LANDMARK &&
            !(state->page == PAGE_ADMIN && isCampusAdmin(state->service))) {
            continue;
        }
        p = screenPoint(state, &map->points[i]);
        distance = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
        if (distance < best) {
            best = distance;
            result = map->points[i].num;
        }
    }
    return result;
}

static void drawMarker(GuiState *state, const Point *point, int role) {
    POINT p = screenPoint(state, point);
    wchar_t number[16];
    /* role：0 普通地点，1 起点，2 终点。 */
    int radius = 10;
    COLORREF color = PRIMARY;
    if (role != 0) {
        radius = 15;
    }
    if (role == 1) {
        color = START_COLOR;
    } else if (role == 2) {
        color = ORANGE;
    }
    if (!role && state->page == PAGE_ADMIN &&
        getPointKind(state->service, point->num) == POINT_JUNCTION) {
        color = MUTED;
    }
    if (state->page == PAGE_ADMIN && adminNodeDisconnected(state, point->num)) {
        color = ORANGE;
    }
    setfillcolor(WHITE);
    solidcircle(p.x, p.y, radius + 3);
    setfillcolor(role ? color : WHITE);
    solidcircle(p.x, p.y, radius);
    setlinestyle(PS_SOLID, 1);
    setlinecolor(color);
    circle(p.x, p.y, radius);
    if (role && state->page != PAGE_ADMIN) {
        wcscpy_s(number, 16, role == 1 ? L"起" : L"终");
    } else {
        swprintf_s(number, 16, L"%d", point->num);
    }
    textIn(box(p.x - radius, p.y - radius, radius * 2 + 1, radius * 2), number, role ? 15 : 11,
        role ? WHITE : color, DT_CENTER | DT_VCENTER | DT_SINGLELINE, true);
}

static void drawMap(GuiState *state) {
    const CampusMap *map = getCampusMap(state->service);
    RECT r = state->mapRect;
    HDC dc = GetImageHDC();
    HRGN clip = CreateRectRgn(r.left, r.top, r.right, r.bottom);
    int i;
    bool adminPage = state->page == PAGE_ADMIN && isCampusAdmin(state->service);
    int startNum = state->startNum;
    int endNum = state->endNum;
    if (adminPage) {
        if (state->adminTab == ADMIN_LOCATIONS) {
            startNum = state->selectedNum;
            endNum = 0;
        } else {
            startNum = state->adminRoadFirst;
            endNum = state->adminRoadSecond;
        }
    }
    card(box(r.left - 1, r.top - 1, r.right - r.left + 2, r.bottom - r.top + 2), EDGE, 14);
    setcliprgn(clip);
    setfillcolor(RGB(232, 239, 215));
    solidrectangle(r.left, r.top, r.right, r.bottom);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchBlt(dc, (int)lround(state->originX), (int)lround(state->originY),
        (int)lround(CAMPUS_IMAGE_WIDTH * state->scale),
        (int)lround(CAMPUS_IMAGE_HEIGHT * state->scale), GetImageHDC(state->mapImage), 0, 0,
        CAMPUS_IMAGE_WIDTH, CAMPUS_IMAGE_HEIGHT, SRCCOPY);
    if (adminPage) {
        setlinestyle(PS_SOLID, 2);
        setlinecolor(RGB(127, 166, 140));
        for (i = 0; i < map->count; ++i) {
            for (int j = i + 1; j < map->count; ++j) {
                if (map->road[i][j] <= 0) {
                    continue;
                }
                POINT p = screenPoint(state, &map->points[i]),
                      q = screenPoint(state, &map->points[j]);
                line(p.x, p.y, q.x, q.y);
            }
        }
        const Point *a = pointByNum(state, startNum);
        const Point *b = pointByNum(state, endNum);
        if (a && b && map->road[a - map->points][b - map->points] > 0) {
            POINT p = screenPoint(state, a), q = screenPoint(state, b);
            setlinestyle(PS_SOLID, 5);
            setlinecolor(PRIMARY);
            line(p.x, p.y, q.x, q.y);
        }
    }
    if (state->page != PAGE_ADMIN && state->routeOptions.status == NAV_OK &&
        state->routeIndex >= 0 && state->routeIndex < state->routeOptions.count) {
        const RouteResult *route = &state->routeOptions.routes[state->routeIndex];
        int pass;
        for (pass = 0; pass < 2; ++pass) {
            setlinestyle(PS_SOLID, pass == 0 ? 9 : 5);
            setlinecolor(pass == 0 ? WHITE : PRIMARY);
            for (i = 1; i < route->length; ++i) {
                const Point *a = pointByNum(state, route->pointNums[i - 1]);
                const Point *b = pointByNum(state, route->pointNums[i]);
                if (a && b) {
                    POINT p = screenPoint(state, a), q = screenPoint(state, b);
                    line(p.x, p.y, q.x, q.y);
                }
            }
        }
    }
    for (i = 0; i < map->count; ++i) {
        const Point *p = &map->points[i];
        if ((getPointKind(state->service, p->num) == POINT_LANDMARK || adminPage) &&
            p->num != startNum && p->num != endNum) {
            drawMarker(state, p, 0);
        }
    }
    if (pointByNum(state, startNum)) {
        drawMarker(state, pointByNum(state, startNum), 1);
    }
    if (pointByNum(state, endNum)) {
        drawMarker(state, pointByNum(state, endNum), 2);
    }
    if (state->hoverNum && !state->dragged && !state->pickingPosition) {
        const Point *p = pointByNum(state, state->hoverNum);
        POINT pos = screenPoint(state, p);
        wchar_t name[256];
        int x, y, width;
        utf8Text(p->name, name);
        font(15, true);
        width = textwidth(name) + 28;
        x = clampInt(pos.x - width / 2, r.left + 8, r.right - width - 8);
        y = clampInt(pos.y - 52, r.top + 8, r.bottom - 42);
        card(box(x, y, width, 34), INK, 8);
        textIn(
            box(x, y, width, 34), name, 15, WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE, false);
    }
    if (adminPage && state->adminTab == ADMIN_LOCATIONS) {
        Point draft = {0};
        draft.x = state->pointDraft.x;
        draft.y = state->pointDraft.y;
        if (state->pointDraft.hasPosition) {
            POINT p = screenPoint(state, &draft);
            setlinestyle(PS_SOLID, 2);
            setlinecolor(PRIMARY);
            setfillcolor(WHITE);
            solidcircle(p.x, p.y, 7);
            circle(p.x, p.y, 12);
            line(p.x - 19, p.y, p.x + 19, p.y);
            line(p.x, p.y - 19, p.x, p.y + 19);
        }
    }
    setcliprgn(NULL);
    DeleteObject(clip);
    setlinestyle(PS_SOLID, 1);
    card(box(r.left + 16, r.bottom - 52, 198, 36), WHITE, 10);
    setfillcolor(START_COLOR);
    solidcircle(r.left + 34, r.bottom - 34, 4);
    label(r.left + 46, r.bottom - 45,
        adminPage && state->adminTab == ADMIN_LOCATIONS ? L"选中" : L"起点", 14, INK, false);
    setfillcolor(adminPage && state->adminTab == ADMIN_LOCATIONS ? PRIMARY : ORANGE);
    solidcircle(r.left + 106, r.bottom - 34, 4);
    label(r.left + 118, r.bottom - 45,
        adminPage && state->adminTab == ADMIN_LOCATIONS ? L"选定位置" : L"终点", 14, INK, false);
    button(state, box(r.right - 166, r.bottom - 52, 38, 36), L"−", false);
    button(state, box(r.right - 124, r.bottom - 52, 66, 36), L"适应", false);
    button(state, box(r.right - 54, r.bottom - 52, 38, 36), L"+", false);
}

static void render(GuiState *state) {
    setbkcolor(PAPER);
    cleardevice();
    setfillcolor(HEADER);
    solidrectangle(0, 0, state->width, 68);
    if (state->logoImage) {
        HDC dc = GetImageHDC();
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, 20, 10, 302, 48, GetImageHDC(state->logoImage), 0, 0,
            state->logoImage->getwidth(), state->logoImage->getheight(), SRCCOPY);
    } else {
        label(20, 22, L"江西师范大学", 26, WHITE, true);
    }
    setlinecolor(RGB(65, 93, 124));
    setlinestyle(PS_SOLID, 1);
    line(342, 18, 342, 50);
    label(362, 21, L"青山湖校区导航", 20, WHITE, false);
    headerButton(state, moduleRect(state, PAGE_ROUTE), L"路线", state->page == PAGE_ROUTE);
    headerButton(state, moduleRect(state, PAGE_ADMIN), L"管理", state->page == PAGE_ADMIN);
    headerButton(state, resetRect(state), L"清空", false);
    if (state->page == PAGE_ADMIN && isCampusAdmin(state->service) && state->showAdminList) {
        drawAdminList(state);
    } else {
        drawMap(state);
        if (state->page == PAGE_ADMIN && isCampusAdmin(state->service)) {
            drawAdminViewButtons(state);
        }
    }
    if (state->page == PAGE_ROUTE) {
        drawRoutePanel(state);
    } else {
        drawAdminPanel(state);
    }
    FlushBatchDraw();
    state->needsRedraw = false;
}

bool isMapControl(const GuiState *state, int x, int y) {
    if (state->page == PAGE_ADMIN && isCampusAdmin(state->service)) {
        if (state->showAdminList) {
            return true;
        }
        RECT adminButtons = box(state->mapRect.left + 16, state->mapRect.top + 12, 316, 30);
        if (inside(adminButtons, x, y)) {
            return true;
        }
    }
    RECT zoomButtons = box(state->mapRect.right - 166, state->mapRect.bottom - 52, 150, 36);
    if (inside(zoomButtons, x, y)) {
        return true;
    }
    RECT legend = box(state->mapRect.left + 16, state->mapRect.bottom - 52, 198, 36);
    return inside(legend, x, y);
}

static bool handleHeaderClick(GuiState *state, int x, int y) {
    for (int page = PAGE_ROUTE; page <= PAGE_ADMIN; ++page) {
        if (!inside(moduleRect(state, page), x, y)) {
            continue;
        }
        if (state->page == page) {
            return true;
        }
        state->page = page;
        state->activeField = !state->startNum ? 0 : 1;
        state->chooserOpen = false;
        configureAdminForm(state);
        return true;
    }
    if (!inside(resetRect(state), x, y)) {
        return false;
    }

    state->startNum = state->endNum = state->selectedNum = 0;
    state->activeField = 0;
    state->chooserOpen = false;
    computeRoute(state);
    if (state->page == PAGE_ADMIN) {
        /* 先销毁控件再重置草稿，避免重建表单时又读回刚清空的文字。 */
        hideCampusForm(&state->form);
        if (state->adminTab == ADMIN_LOCATIONS) {
            resetAdminPoint(state);
        }
        adminMessage(state, L"", false);
        configureAdminForm(state);
    }
    return true;
}

static void handleMapClick(GuiState *state, int x, int y) {
    RECT map = state->mapRect;
    int centerX = (map.left + map.right) / 2;
    int centerY = (map.top + map.bottom) / 2;
    if (inside(box(map.right - 166, map.bottom - 52, 38, 36), x, y)) {
        zoomMap(state, 1 / 1.3, centerX, centerY);
    } else if (inside(box(map.right - 124, map.bottom - 52, 66, 36), x, y)) {
        fitMap(state);
    } else if (inside(box(map.right - 54, map.bottom - 52, 38, 36), x, y)) {
        zoomMap(state, 1.3, centerX, centerY);
    } else if (!isMapControl(state, x, y)) {
        bool pickingLocation = state->page == PAGE_ADMIN && isCampusAdmin(state->service) &&
                               state->adminTab == ADMIN_LOCATIONS && state->pickingPosition;
        if (pickingLocation && inside(map, x, y)) {
            POINT position;
            if (imagePoint(state, x, y, &position)) {
                state->pointDraft.x = position.x;
                state->pointDraft.y = position.y;
                state->pointDraft.hasPosition = true;
                state->pickingPosition = false;
                adminMessage(state, L"位置已选定。", false);
            }
            return;
        }
        int number = hitPoint(state, x, y);
        if (number) {
            selectPoint(state, number);
        } else {
            state->chooserOpen = false;
        }
    }
}

/* 控件先消费点击，最后才处理底图，避免一次点击同时选中记录和地图位置。 */
void handleClick(GuiState *state, int x, int y) {
    if (handleHeaderClick(state, x, y)) {
        return;
    }
    if (state->page == PAGE_ADMIN) {
        if (inside(box(state->panelX, 80, 324, state->height - 96), x, y)) {
            handleAdminPanelClick(state, x, y);
            return;
        }
        if (isCampusAdmin(state->service) && handleAdminMapClick(state, x, y)) {
            return;
        }
    } else {
        if (handleEndpointClick(state, x, y)) {
            return;
        }
        if (state->page == PAGE_ROUTE && handleRouteOptionsClick(state, x, y)) {
            return;
        }
    }
    handleMapClick(state, x, y);
}

void handleWindowMessage(GuiState *state, const ExMessage *m) {
    if (m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST) {
        state->mouseX = m->x;
        state->mouseY = m->y;
    }
    switch (m->message) {
        case WM_LBUTTONDOWN:
            state->downX = state->lastX = m->x;
            state->downY = state->lastY = m->y;
            state->dragged = false;
            state->mouseDown =
                inside(state->mapRect, m->x, m->y) && !isMapControl(state, m->x, m->y);
            if (state->mouseDown) {
                setcapture();
            }
            break;
        case WM_MOUSEMOVE:
            if (state->mouseDown && m->lbutton) {
                if (abs(m->x - state->downX) + abs(m->y - state->downY) > 5) {
                    state->dragged = true;
                }
                if (state->dragged) {
                    state->originX += m->x - state->lastX;
                    state->originY += m->y - state->lastY;
                    constrainMap(state);
                }
            } else {
                state->mouseDown = false;
            }
            state->lastX = m->x;
            state->lastY = m->y;
            state->hoverNum =
                state->page == PAGE_ADMIN && state->showAdminList ? 0 : hitPoint(state, m->x, m->y);
            break;
        case WM_LBUTTONUP:
            if (state->mouseDown) {
                releasecapture();
            }
            if (!state->dragged) {
                handleClick(state, m->x, m->y);
            }
            state->mouseDown = state->dragged = false;
            state->hoverNum =
                state->page == PAGE_ADMIN && state->showAdminList ? 0 : hitPoint(state, m->x, m->y);
            break;
        case WM_MOUSEWHEEL:
            if (state->page == PAGE_ADMIN && isCampusAdmin(state->service) &&
                state->showAdminList && inside(state->mapRect, m->x, m->y)) {
                state->adminScroll += m->wheel > 0 ? -2 : 2;
            } else if (inside(state->mapRect, m->x, m->y)) {
                zoomMap(state, pow(1.2, (double)m->wheel / WHEEL_DELTA), m->x, m->y);
                state->hoverNum = hitPoint(state, m->x, m->y);
            } else if (state->chooserOpen) {
                state->listScroll += m->wheel > 0 ? -2 : 2;
            }
            break;
        case WM_KEYDOWN:
            if (m->vkcode == VK_ESCAPE) {
                state->chooserOpen = false;
                state->pickingPosition = false;
            }
            if (m->vkcode == VK_F12) {
                wchar_t path[MAX_PATH];
                if (exeFilePath(L"campus-preview.png", path)) {
                    saveimage(path);
                }
            }
            break;
        case WM_ACTIVATE:
        case WM_SIZE:
            break;
        default:
            return;
    }
    state->needsRedraw = true;
}

int runCampusGui(void) {
    GuiState state = {0};
    IMAGE mapImage, logoImage;
    wchar_t path[MAX_PATH];
    RECT work;
    ExMessage message;
    state.service = createCampusService();
    if (state.service == NULL || !startCampusService(state.service, NULL)) {
        MessageBoxW(NULL,
            L"启动失败。请检查 EXE 同目录的 campus.txt 和 campus.txt.kinds "
            L"是否完整、格式正确且相互匹配。",
            L"校园导航", MB_OK | MB_ICONERROR);
        destroyCampusService(state.service);
        return 1;
    }
    if (!exeFilePath(L"assets\\campus-plan.jpg", path) || loadimage(&mapImage, path) != NO_ERROR ||
        mapImage.getwidth() != CAMPUS_IMAGE_WIDTH || mapImage.getheight() != CAMPUS_IMAGE_HEIGHT) {
        MessageBoxW(NULL, L"无法读取 1575 × 1191 校园底图。请将 assets 文件夹与 EXE 一起保留。",
            L"校园导航", MB_OK | MB_ICONERROR);
        destroyCampusService(state.service);
        return 1;
    }
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    state.width = clampInt(work.right - work.left - 48, 1040, 1280);
    state.height = clampInt(work.bottom - work.top - 64, 760, 850);
    state.panelX = state.width - 340;
    state.mapRect = box(16, 80, state.panelX - 32, state.height - 96);
    state.travelMode = TRAVEL_WALKING;
    state.routeOptions = initRouteOptions();
    state.connectivity = initAllDistancesResult();
    state.mapImage = &mapImage;
    if (exeFilePath(L"assets\\jxnu-logo.png", path) && loadimage(&logoImage, path) == NO_ERROR) {
        state.logoImage = &logoImage;
    }
    state.window = initgraph(state.width, state.height);
    if (!state.window) {
        destroyCampusService(state.service);
        return 1;
    }
    if (!initCampusForm(&state.form, state.window)) {
        MessageBoxW(state.window, L"管理输入组件初始化失败。", L"启动失败", MB_OK | MB_ICONERROR);
        closegraph();
        destroyCampusService(state.service);
        return 1;
    }
    SetWindowTextW(state.window, L"江西师范大学 · 青山湖校区导航");
    SetWindowPos(state.window, NULL, work.left + (work.right - work.left - state.width) / 2,
        work.top + (work.bottom - work.top - state.height) / 2 - 20, 0, 0,
        SWP_NOSIZE | SWP_NOZORDER);
    fitMap(&state);
    state.mouseX = state.mouseY = -1;
    state.needsRedraw = true;
    BeginBatchDraw();
    /* 全程序只有此处一个图形事件循环；页面切换只改状态。 */
    while (IsWindow(state.window)) {
        while (peekmessage(&message, EX_MOUSE | EX_KEY | EX_WINDOW)) {
            handleWindowMessage(&state, &message);
        }
        processFormEvents(&state);
        if (takeCampusCloseRequest(&state.form) && confirmClose(&state)) {
            break;
        }
        if (state.needsRedraw) {
            render(&state);
        }
        Sleep(12);
    }
    destroyCampusForm(&state.form);
    closegraph();
    destroyCampusService(state.service);
    return 0;
}
