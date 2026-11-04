#define _CRT_SECURE_NO_WARNINGS
#include "campus.h"
#define NOMINMAX
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <io.h> /* _commit：保存时将缓冲数据提交到文件。 */
#include "campus_file.h"
#include <windows.h> /* 获取程序目录、处理中文路径及替换文件。 */
#include <wchar.h>   /* wcsrchr 等宽字符串函数。 */

static bool validCount(const CampusMap *map) {
    return map != NULL && map->count >= 0 && map->count <= MAX_POINTS;
}

int countTextCharacters(const char *text) {
    if (text == NULL) {
        return -1;
    }
    int count = 0;
    for (int i = 0; text[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)text[i];
        /* UTF-8 的 128～191 是同一个字的后续字节，不重复计数。 */
        if (ch < 128 || ch >= 192) {
            count++;
        }
    }
    return count;
}

static bool validText(const char *text, int capacity, bool requireName, int maxCharacters) {
    if (text == NULL) {
        return false;
    }
    int length = 0;
    while (length < capacity && text[length] != '\0') {
        length++;
    }
    if (length == capacity) {
        return false;
    }

    bool hasContent = false;
    for (int i = 0; i < length; i++) {
        unsigned char ch = (unsigned char)(text[i]);
        if ((ch < 32 && ch != '\t') || ch == 127) {
            return false;
        }
        if (!isspace(ch)) {
            hasContent = true;
        }
    }
    if (requireName && !hasContent) {
        return false;
    }
    if (length > 0 &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, length, NULL, 0) == 0) {
        return false;
    }
    return countTextCharacters(text) <= maxCharacters;
}

bool validatePoint(const Point *point) {
    return point != NULL && point->num > 0 && point->x >= 0 && point->x < CAMPUS_IMAGE_WIDTH &&
           point->y >= 0 && point->y < CAMPUS_IMAGE_HEIGHT &&
           validText(point->name, sizeof(point->name), true, MAX_NAME_CHARS) &&
           validText(point->intro, sizeof(point->intro), false, MAX_INTRO_CHARS);
}

bool validateMap(const CampusMap *map) {
    if (!validCount(map)) {
        return false;
    }
    for (int i = 0; i < map->count; i++) {
        if (!validatePoint(&map->points[i]) || map->road[i][i] != 0) {
            return false;
        }
        for (int j = 0; j < i; j++) {
            if (map->points[i].num == map->points[j].num || map->road[i][j] != map->road[j][i] ||
                (map->road[i][j] != -1 && map->road[i][j] <= 0)) {
                return false;
            }
        }
    }
    return true;
}

CampusMap initMap(void) {
    CampusMap map = {0};

    for (int i = 0; i < MAX_POINTS; i++) {
        for (int j = 0; j < MAX_POINTS; j++) {
            if (i == j) {
                map.road[i][j] = 0;
            } else {
                map.road[i][j] = -1;
            }
        }
    }
    return map;
}

bool addPoint(CampusMap *map, Point point) {
    if (!validCount(map) || map->count >= MAX_POINTS || !validatePoint(&point)) {
        return false;
    }
    for (int i = 0; i < map->count; i++) {
        if (map->points[i].num == point.num) {
            return false;
        }
    }
    for (int i = 0; i < MAX_POINTS; i++) {
        map->road[map->count][i] = -1;
        map->road[i][map->count] = -1;
    }
    map->road[map->count][map->count] = 0;
    map->points[map->count] = point;
    map->count++;
    return true;
}

int findIndexByNum(int num1, CampusMap *map) {
    if (!validCount(map) || num1 <= 0) {
        return -1;
    }
    for (int i = 0; i < map->count; i++) {
        if (map->points[i].num == num1) {
            return i;
        }
    }
    return -1;
}

bool addRoad(int num1, int num2, int dis, CampusMap *map) {
    if (num1 == num2 || dis <= 0) {
        return false;
    }
    int index1 = findIndexByNum(num1, map);
    int index2 = findIndexByNum(num2, map);
    if (index1 == -1 || index2 == -1) {
        return false;
    }
    if (map->road[index1][index2] != -1 || map->road[index2][index1] != -1) {
        return false;
    }
    map->road[index1][index2] = dis;
    map->road[index2][index1] = dis;
    return true;
}

bool deleteRoad(int num1, int num2, CampusMap *map) {
    if (num1 == num2) {
        return false;
    }
    int index1 = findIndexByNum(num1, map);
    int index2 = findIndexByNum(num2, map);
    if (index1 == -1 || index2 == -1) {
        return false;
    }
    if (map->road[index1][index2] == -1 || map->road[index2][index1] == -1) {
        return false;
    }
    map->road[index1][index2] = -1;
    map->road[index2][index1] = -1;
    return true;
}

bool updateRoadDistance(int num1, int num2, CampusMap *map, int dis) {
    if (num1 == num2) {
        return false;
    }
    if (dis <= 0) {
        return false;
    }
    int index1 = findIndexByNum(num1, map);
    int index2 = findIndexByNum(num2, map);
    if (index1 == -1 || index2 == -1) {
        return false;
    }
    if (map->road[index1][index2] == -1 || map->road[index2][index1] == -1) {
        return false;
    }
    map->road[index1][index2] = dis;
    map->road[index2][index1] = dis;

    return true;
}

bool findRoad(int num, CampusMap *map) {
    int index = findIndexByNum(num, map);
    if (index == -1) {
        return false;
    }
    bool flag = false;
    for (int i = 0; i < map->count; i++) {
        if (map->road[index][i] > 0) {
            printf("连接地点：%s -> %s\n", map->points[index].name, map->points[i].name);
            printf("道路距离：%d\n", map->road[index][i]);
            flag = true;
        }
    }
    if (!flag) {
        printf("暂无直接相连的道路");
    }
    return true;
}

bool inquiryLocation(int num, CampusMap *map) {
    int index = findIndexByNum(num, map);
    if (index == -1) {
        printf("地点不存在");
        return false;
    }
    printf("地点信息：");
    printf("%s\n%s\n", map->points[index].name, map->points[index].intro);
    return true;
}

int estimateRoadMeters(const Point *first, const Point *second) {
    if (!first || !second || !validatePoint(first) || !validatePoint(second)) {
        return -1;
    }
    int dx = first->x - second->x, dy = first->y - second->y;
    if (dx < 0) {
        dx = -dx;
    }
    if (dy < 0) {
        dy = -dy;
    }
    int pixels = dx + dy;
    if (pixels == 0) {
        return -1;
    }
    int meters = (int)(pixels * CAMPUS_METERS_PER_PIXEL + 0.5);
    if (meters < 1) {
        meters = 1;
    }
    return meters;
}

bool changeLocationInformation(int num, CampusMap *map, Point point) {
    int index = findIndexByNum(num, map);
    if (index == -1) {
        return false;
    }
    point.num = map->points[index].num;
    if (!validatePoint(&point)) {
        return false;
    }
    map->points[index] = point;
    return true;
}

bool deleteLocation(int num, CampusMap *map) {
    int index = findIndexByNum(num, map);
    if (index == -1) {
        return false;
    }
    /* 用末尾地点补空位，并同步搬移矩阵的行、列；地点编号不变，下标会变。 */
    int last = map->count - 1;
    map->points[index] = map->points[last];
    for (int i = 0; i < map->count; i++) {
        if (i == index) {
            continue;
        }
        map->road[i][index] = map->road[i][last];
        map->road[index][i] = map->road[last][i];
    }
    for (int i = 0; i < MAX_POINTS; i++) {
        map->road[last][i] = -1;
        map->road[i][last] = -1;
    }
    map->road[last][last] = 0;
    Point emptyPoint = {0};
    map->points[last] = emptyPoint;
    map->count--;
    return true;
}

int countRoad(CampusMap *map) {
    if (!validCount(map)) {
        return -1;
    }
    int count = 0;
    for (int i = 0; i < map->count; i++) {
        for (int j = 0; j < i; j++) {
            if (map->road[i][j] > 0) {
                count++;
            }
        }
    }
    return count;
}

void printRoad(CampusMap *map, FILE *fp) {
    if (!validCount(map) || fp == NULL) {
        return;
    }
    /* 无向图只输出矩阵的一半，每条双向道路在文件中保存一次。 */
    for (int i = 0; i < map->count; i++) {
        for (int j = 0; j < i; j++) {
            if (map->road[i][j] > 0) {
                if (fprintf(fp, "%d %d %d\n", map->points[i].num, map->points[j].num,
                        map->road[i][j]) < 0) {
                    return;
                }
            }
        }
    }
}

static bool writeMapFile(FILE *fp, void *context) {
    CampusMap *map = (CampusMap *)context;
    if (fprintf(fp, "%d\n", map->count) < 0) {
        return false;
    }
    for (int i = 0; i < map->count; i++) {
        const Point *p = &map->points[i];
        if (fprintf(fp, "%d %d %d\n%s\n%s\n", p->num, p->x, p->y, p->name, p->intro) < 0) {
            return false;
        }
    }
    if (fprintf(fp, "%d\n", countRoad(map)) < 0) {
        return false;
    }
    printRoad(map, fp);
    return ferror(fp) == 0;
}

// 不截断行；兼容 CRLF 和最后一行无换行。
static bool readLine(FILE *fp, char *line, int capacity) {
    int length = 0;
    int ch = EOF;
    while ((ch = fgetc(fp)) != EOF && ch != '\n') {
        if (ch == '\0' || length >= capacity - 1) {
            return false;
        }
        line[length++] = (char)(ch);
    }
    if (ferror(fp) || (ch == EOF && length == 0)) {
        return false;
    }
    if (length > 0 && line[length - 1] == '\r') {
        length--;
    }
    line[length] = '\0';
    return true;
}

static bool parseIntegers(const char *line, int *values, int count) {
    int position = 0;
    for (int i = 0; i < count; i++) {
        while (isspace((unsigned char)line[position])) {
            position++;
        }
        char *end = NULL;
        errno = 0;
        /* strtol 能检查超出 int 范围的输入，不能直接换成 atoi。 */
        long value = strtol(line + position, &end, 10);
        if (end == line + position || errno == ERANGE || value < INT_MIN || value > INT_MAX ||
            (*end != '\0' && !isspace((unsigned char)(*end)))) {
            return false;
        }
        values[i] = (int)(value);
        position = (int)(end - line);
    }
    while (isspace((unsigned char)line[position])) {
        position++;
    }
    return line[position] == '\0';
}

static bool readTextLine(FILE *fp, char *text, int capacity) {
    char line[512];
    if (!readLine(fp, line, sizeof(line)) || strlen(line) >= (size_t)(capacity)) {
        return false;
    }
    strcpy(text, line);
    return true;
}

static bool readMap(FILE *fp, CampusMap *map) {
    char line[512];
    int n = 0;
    if (!readLine(fp, line, sizeof(line))) {
        return false;
    }
    const char *firstLine = line;
    if (strncmp(line, "\xEF\xBB\xBF", 3) == 0) {
        firstLine += 3;
    }
    if (!parseIntegers(firstLine, &n, 1) || n < 0 || n > MAX_POINTS) {
        return false;
    }

    for (int i = 0; i < n; i++) {
        Point point = {0};
        int fields[3];
        if (!readLine(fp, line, sizeof(line)) || !parseIntegers(line, fields, 3)) {
            return false;
        }
        point.num = fields[0];
        point.x = fields[1];
        point.y = fields[2];
        if (!readTextLine(fp, point.name, sizeof(point.name)) ||
            !readTextLine(fp, point.intro, sizeof(point.intro)) || !addPoint(map, point)) {
            return false;
        }
    }

    int roadCount = 0;
    if (!readLine(fp, line, sizeof(line)) || !parseIntegers(line, &roadCount, 1) || roadCount < 0 ||
        roadCount > n * (n - 1) / 2) {
        return false;
    }
    for (int i = 0; i < roadCount; i++) {
        int fields[3];
        if (!readLine(fp, line, sizeof(line)) || !parseIntegers(line, fields, 3) ||
            !addRoad(fields[0], fields[1], fields[2], map)) {
            return false;
        }
    }
    int ch = EOF;
    while ((ch = fgetc(fp)) != EOF) {
        if (!isspace((unsigned char)(ch))) {
            return false;
        }
    }
    return ferror(fp) == 0 && validateMap(map);
}

bool saveMapToFile(CampusMap *map, const char *path) {
    return validateMap(map) && campusAtomicWrite(path, writeMapFile, map);
}

bool loadMapFromFile(CampusMap *map, const char *path) {
    if (map == NULL) {
        return false;
    }
    FILE *fp = campusOpenRead(path);
    if (fp == NULL) {
        return false;
    }
    CampusMap temporary = initMap();
    bool success = readMap(fp, &temporary);
    if (fclose(fp) != 0) {
        success = false;
    }
    if (success) {
        /* 完整读取、校验和关闭成功后，再替换调用者的地图。 */
        *map = temporary;
    }
    return success;
}

bool saveMap(CampusMap *map) {
    char *path = campusDefaultMapPath();
    bool success = path != NULL && saveMapToFile(map, path);
    free(path);
    return success;
}

bool loadMap(CampusMap *map) {
    char *path = campusDefaultMapPath();
    bool success = path != NULL && loadMapFromFile(map, path);
    free(path);
    return success;
}

/* 以下是 Windows 文件工具，负责中文路径与安全替换文件。 */
static wchar_t *campusWidePath(const char *path) {
    if (path == NULL || path[0] == '\0') {
        return NULL;
    }
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (size <= 1) {
        return NULL;
    }
    wchar_t *wide = (wchar_t *)malloc((size_t)size * sizeof(wchar_t));
    if (wide == NULL) {
        return NULL;
    }
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, size)) {
        free(wide);
        return NULL;
    }
    return wide;
}

FILE *campusOpenRead(const char *path) {
    wchar_t *wide = campusWidePath(path);
    if (wide == NULL) {
        return NULL;
    }
    FILE *file = _wfopen(wide, L"rb");
    free(wide);
    return file;
}

bool campusFileExists(const char *path) {
    wchar_t *wide = campusWidePath(path);
    if (wide == NULL) {
        return false;
    }
    DWORD attributes = GetFileAttributesW(wide);
    free(wide);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

char *campusDefaultMapPath(void) {
    wchar_t *wide = (wchar_t *)malloc(32768 * sizeof(wchar_t));
    if (wide == NULL) {
        return NULL;
    }
    DWORD length = GetModuleFileNameW(NULL, wide, 32768);
    if (length == 0 || length >= 32768) {
        free(wide);
        return NULL;
    }
    wchar_t *slash = wcsrchr(wide, L'\\');
    if (slash == NULL || (size_t)(slash - wide) + 12 >= 32768) {
        free(wide);
        return NULL;
    }
    wcscpy(slash + 1, L"campus.txt");
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
    char *path = NULL;
    if (size > 1) {
        path = (char *)malloc((size_t)size);
    }
    if (path != NULL && !WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, size, NULL, NULL)) {
        free(path);
        path = NULL;
    }
    free(wide);
    return path;
}

/* 先写同目录临时文件，成功关闭后再替换原文件，避免保存失败截断校园数据。 */
bool campusAtomicWrite(const char *path, CampusFileWriter writer, void *context) {
    if (writer == NULL) {
        return false;
    }
    wchar_t *wide = campusWidePath(path);
    if (wide == NULL) {
        return false;
    }
    wchar_t *absolute = (wchar_t *)malloc(32768 * sizeof(wchar_t));
    if (absolute == NULL) {
        free(wide);
        return false;
    }
    DWORD length = GetFullPathNameW(wide, 32768, absolute, NULL);
    free(wide);
    if (length == 0 || length >= 32768) {
        free(absolute);
        return false;
    }
    wchar_t *slash = wcsrchr(absolute, L'\\');
    if (slash == NULL) {
        free(absolute);
        return false;
    }
    wchar_t saved = slash[1];
    slash[1] = L'\0';
    wchar_t temporary[MAX_PATH];
    bool created = GetTempFileNameW(absolute, L"cmp", 0, temporary) != 0;
    slash[1] = saved;
    if (!created) {
        free(absolute);
        return false;
    }
    FILE *fp = _wfopen(temporary, L"wb");
    if (fp == NULL) {
        DeleteFileW(temporary);
        free(absolute);
        return false;
    }
    bool success = writer(fp, context);
    if (ferror(fp) || fflush(fp) != 0) {
        success = false;
    }
    if (success && _commit(_fileno(fp)) != 0) {
        success = false;
    }
    if (fclose(fp) != 0) {
        success = false;
    }
    if (success) {
        success = MoveFileExW(
                      temporary, absolute, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
    if (!success) {
        DeleteFileW(temporary);
    }
    free(absolute);
    return success;
}
