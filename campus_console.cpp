#define _CRT_SECURE_NO_WARNINGS
#include "campus_console.h"
#include "campus_service.h"
#include "campus_navigation.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool readText(const char *prompt, char *text, size_t capacity) {
    printf("%s", prompt);
    fflush(stdout);
    size_t length = 0;
    bool overflow = false;
    int ch;
    while ((ch = getchar()) != EOF && ch != '\n') {
        if (length < capacity) {
            text[length++] = (char)ch;
        } else {
            overflow = true;
        }
    }
    if (ch == EOF && length == 0 && !overflow) {
        return false;
    }
    if (length > 0 && text[length - 1] == '\r') {
        length--;
    }
    if (overflow || length >= capacity || memchr(text, '\0', length) != NULL) {
        printf("输入过长或含无效字符。\n");
        return false;
    }
    text[length] = '\0';
    return true;
}

static bool readNumber(const char *prompt, int *number) {
    char text[100];
    if (!readText(prompt, text, sizeof(text))) {
        return false;
    }
    errno = 0;
    char *end = NULL;
    long value = strtol(text, &end, 10);
    bool consumed = end != text;
    while (*end == ' ' || *end == '\t') {
        end++;
    }
    if (!consumed || *end != '\0' || errno == ERANGE || value < INT_MIN || value > INT_MAX) {
        printf("请输入有效整数。\n");
        return false;
    }
    *number = (int)(value);
    return true;
}

static void showStatus(int status) {
    switch (status) {
        case SERVICE_OK:
            printf("修改成功，尚未保存；旧导航结果已清除。\n");
            break;
        case SERVICE_NOT_LOGGED_IN:
            printf("请先登录管理员。\n");
            break;
        case SERVICE_INVALID_POINT:
            printf("操作失败：地点不存在、编号重复或地点信息无效。\n");
            break;
        case SERVICE_INVALID_ROAD:
            printf("操作失败：端点无效、道路不存在/重复，或距离不是正数。\n");
            break;
        case SERVICE_INVALID_KIND:
            printf("操作失败：地点类型无效。\n");
            break;
        case SERVICE_SAVE_FAILED:
            printf("保存失败：检查目录权限、只读属性或文件占用；修改仍在内存。\n");
            break;
    }
}

static void listPoints(const CampusService *service) {
    for (int i = 0; i < getCampusMap(service)->count; i++) {
        const Point p = getCampusMap(service)->points[i];
        if (isCampusAdmin(service) || getPointKind(service, p.num) == POINT_LANDMARK) {
            const char *kindText = "";
            if (getPointKind(service, p.num) == POINT_JUNCTION) {
                kindText = "（道路辅助点）";
            }
            printf("%d %s%s\n", p.num, p.name, kindText);
        }
    }
}

static void showPoint(const CampusService *service) {
    int num = 0;
    if (!readNumber("地点编号：", &num)) {
        return;
    }
    Point point = {0};
    if (!getServicePoint(service, num, &point)) {
        printf("地点不存在。\n");
        return;
    }
    printf("%d %s\n%s\n", point.num, point.name, point.intro);
    RoadInfo roads[MAX_POINTS];
    int count = getAdjacentRoads(service, num, roads);
    if (count == 0) {
        printf("暂无直接相连道路。\n");
    }
    for (int i = 0; i < count; i++) {
        Point neighbor = {0};
        getServicePoint(service, roads[i].pointNum, &neighbor);
        printf("→ %d %s：%d 米\n", neighbor.num, neighbor.name, roads[i].meters);
    }
}

static void navigate(CampusService *service) {
    int start = 0, end = 0, choice = 0;
    if (!readNumber("起点编号：", &start) || !readNumber("终点编号：", &end) ||
        !readNumber("交通方式（1步行 2自行车 3电动车）：", &choice)) {
        return;
    }
    if (choice < 1 || choice > 3) {
        printf("交通方式无效。\n");
        return;
    }
    RouteResult route = findShortestRoute(start, end, getCampusMap(service));
    if (route.status == NAV_UNREACHABLE) {
        printf("两点不可达。\n");
        return;
    }
    if (route.status != NAV_OK) {
        printf("导航失败，请检查起终点和地图数据。\n");
        return;
    }
    printf("路线：");
    for (int i = 0; i < route.length; i++) {
        Point point = {0};
        getServicePoint(service, route.pointNums[i], &point);
        if (i > 0) {
            printf(" → ");
        }
        printf("%d %s", point.num, point.name);
    }
    /* 菜单是 1/2/3，交通方式常量是 0/1/2。 */
    double seconds = estimateTravelTime(route.totalMeters, choice - 1);
    printf("\n总距离：%lld 米\n", route.totalMeters);
    if (seconds < 60.0) {
        printf("预计时间：%.1f 秒\n", seconds);
    } else {
        printf("预计时间：%.1f 分钟\n", seconds / 60.0);
    }
}

static void showDistances(CampusService *service) {
    int start = 0;
    if (!readNumber("起点编号：", &start)) {
        return;
    }
    AllDistancesResult result = findAllShortestDistances(start, getCampusMap(service));
    if (result.status != NAV_OK) {
        printf("起点不存在或地图无效。\n");
        return;
    }
    for (int i = 0; i < result.count; i++) {
        const DistanceEntry entry = result.entries[i];
        if (getPointKind(service, entry.pointNum) != POINT_LANDMARK) {
            continue;
        }
        Point point = {0};
        getServicePoint(service, entry.pointNum, &point);
        if (entry.reachable) {
            printf("%d %s：%lld 米\n", point.num, point.name, entry.meters);
        } else {
            printf("%d %s：不可达\n", point.num, point.name);
        }
    }
}

static void showReachable(const CampusService *service) {
    int start = 0;
    if (!readNumber("起点编号：", &start)) {
        return;
    }
    AllDistancesResult result = findAllShortestDistances(start, getCampusMap(service));
    if (result.status != NAV_OK) {
        printf("起点不存在或地图无效。\n");
        return;
    }
    printf("可到达的地点（隐藏道路辅助点）：\n");
    for (int i = 0; i < result.count; i++) {
        const DistanceEntry entry = result.entries[i];
        Point point = {0};
        if (entry.reachable && getPointKind(service, entry.pointNum) == POINT_LANDMARK &&
            getServicePoint(service, entry.pointNum, &point)) {
            printf("%d %s\n", point.num, point.name);
        }
    }
}

static void editPoint(CampusService *service, bool creating) {
    Point point = {0};
    int kind = 0;
    if (!readNumber("地点编号：", &point.num)) {
        return;
    }
    int num = point.num;
    if (!creating && !getServicePoint(service, num, &point)) {
        printf("地点不存在。\n");
        return;
    }
    if (!readText("名称（最多10字）：", point.name, sizeof(point.name)) ||
        !readText("介绍（最多100字）：", point.intro, sizeof(point.intro))) {
        return;
    }
    if (countTextCharacters(point.name) > MAX_NAME_CHARS ||
        countTextCharacters(point.intro) > MAX_INTRO_CHARS) {
        printf("字数超限\n");
        return;
    }
    if (!readNumber("原图 x：", &point.x) || !readNumber("原图 y：", &point.y) ||
        !readNumber("类型（1地点 2道路辅助点）：", &kind)) {
        return;
    }
    if (kind != 1 && kind != 2) {
        printf("地点类型无效。\n");
        return;
    }
    int type = POINT_LANDMARK;
    if (kind == 2) {
        type = POINT_JUNCTION;
    }
    if (creating) {
        showStatus(addServiceLocation(service, point, type));
    } else {
        showStatus(editServiceLocation(service, num, point, type));
    }
}

static void adminAction(CampusService *service, int command) {
    if (!isCampusAdmin(service)) {
        showStatus(SERVICE_NOT_LOGGED_IN);
        return;
    }
    int first = 0, second = 0;
    if (command == 7 || command == 8) {
        editPoint(service, command == 7);
        return;
    }
    if (command == 9) {
        if (readNumber("删除地点编号（同时删除相连道路）：", &first)) {
            showStatus(removeServiceLocation(service, first));
        }
    } else if (command >= 10 && command <= 12) {
        if (!readNumber("第一端编号：", &first) || !readNumber("第二端编号：", &second)) {
            return;
        }
        int nums[2] = {first, second};
        int meters = estimateServiceRoadMeters(service, first, second);
        if (command != 12 && meters > 0) {
            printf("按原图曼哈顿距离和比例尺自动计算：%d 米。\n", meters);
        }
        if (command == 10) {
            showStatus(createServiceRoadChain(service, nums, 2));
        } else if (command == 11) {
            showStatus(recalculateServiceRoadChain(service, nums, 2));
        } else {
            showStatus(removeServiceRoadChain(service, nums, 2));
        }
    } else if (command == 13) {
        int status = saveCampusService(service);
        if (status == SERVICE_OK) {
            printf("保存成功，重启后将读取已保存的数据。\n");
        } else {
            showStatus(status);
        }
    } else if (command == 14) {
        logoutAdmin(service);
        printf("管理员已退出登录。\n");
    } else {
        printf("菜单编号无效。\n");
    }
}

static bool mayExit(CampusService *service) {
    if (!hasCampusChanges(service)) {
        return true;
    }
    int choice = 0;
    if (!readNumber("尚未保存：1保存并退出，2放弃修改退出，0返回：", &choice)) {
        return feof(stdin) != 0;
    }
    if (choice == 2) {
        return true;
    }
    if (choice == 1) {
        int status = saveCampusService(service);
        if (status == SERVICE_OK) {
            return true;
        }
        showStatus(status);
    }
    return false;
}

int runCampusConsole(void) {
    CampusService *service = createCampusService();
    if (service == NULL) {
        printf("内存分配失败。\n");
        return 1;
    }
    if (!startCampusService(service, NULL)) {
        printf("启动失败：请检查 EXE 同目录的 campus.txt 和 campus.txt.kinds "
               "是否存在、格式正确且相互匹配。\n");
        destroyCampusService(service);
        return 1;
    }
    int roads = 0;
    for (int i = 0; i < getCampusMap(service)->count; i++) {
        for (int j = 0; j < i; j++) {
            if (getCampusMap(service)->road[i][j] > 0) {
                roads++;
            }
        }
    }
    printf("地图：%d 个地点，%d 个辅助点，%d 条双向道路。\n", countLandmarks(service),
        getCampusMap(service)->count - countLandmarks(service), roads);
    printf("路段米数为估算，入口和通行情况待核实；三种交通方式共用最短距离路线。\n");
    while (true) {
        printf("\n1地点列表 2地点介绍及相邻道路 3导航 4全部最短距离 5可达性 6管理员登录 0退出\n");
        if (isCampusAdmin(service)) {
            printf("7新增地点 8修改地点 9删除地点 10新增路段 11重算路段 12删除路段 13保存 "
                   "14退出登录\n");
        }
        int command = 0;
        if (!readNumber("选择：", &command)) {
            if (feof(stdin) != 0) {
                break;
            }
            continue;
        }
        if (command == 0) {
            if (mayExit(service)) {
                break;
            }
        } else if (command == 1) {
            listPoints(service);
        } else if (command == 2) {
            showPoint(service);
        } else if (command == 3) {
            navigate(service);
        } else if (command == 4) {
            showDistances(service);
        } else if (command == 5) {
            showReachable(service);
        } else if (command == 6) {
            char user[100], password[100];
            if (readText("管理员账号：", user, sizeof(user)) &&
                readText("密码：", password, sizeof(password))) {
                if (loginAdmin(service, user, password)) {
                    printf("登录成功。\n");
                } else {
                    printf("登录失败。\n");
                }
            }
        } else {
            adminAction(service, command);
        }
    }
    if (hasCampusChanges(service)) {
        printf("未保存的修改已放弃。\n");
    }
    destroyCampusService(service);
    return 0;
}
