#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include "campus_service.h"
#include "campus_file.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <windows.h>
#include <bcrypt.h> /* 计算地图摘要，核对 campus.txt 与分类文件是否匹配。 */
#ifdef _MSC_VER
#pragma comment(lib, "bcrypt.lib")
#endif

typedef struct {
    char digest[65];
    int count;
    int nums[MAX_POINTS];
    int kinds[MAX_POINTS];
} KindSnapshot;

struct CampusService {
    CampusMap map;
    /* 与 map.points 使用相同下标，删除地点补位时也要同步移动分类。 */
    int kinds[MAX_POINTS];
    bool ready;
    bool admin;
    bool hasUnsavedChanges;
    char *path;
    char *kindPath;
    KindSnapshot saved;
};

static bool validKind(int kind) {
    return kind == POINT_LANDMARK || kind == POINT_JUNCTION;
}

static bool hashBytes(BCRYPT_HASH_HANDLE hash, const void *bytes, size_t size) {
    return BCryptHashData(hash, (PUCHAR)bytes, (ULONG)size, 0) >= 0;
}

/* 与此前分类文件的 SHA-256 输入一致，只包含有效字段，不含填充字节。 */
static bool digestMap(const CampusMap *map, char text[65]) {
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    unsigned char digest[32];
    const char digits[] = "0123456789abcdef";
    bool ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0;
    if (ok) {
        ok = BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0) >= 0;
    }
    if (ok) {
        ok = hashBytes(hash, &map->count, sizeof(int));
    }
    for (int i = 0; ok && i < map->count; i++) {
        const Point *point = &map->points[i];
        ok = hashBytes(hash, &point->num, sizeof(int)) && hashBytes(hash, &point->x, sizeof(int)) &&
             hashBytes(hash, &point->y, sizeof(int)) &&
             hashBytes(hash, point->name, strlen(point->name) + 1) &&
             hashBytes(hash, point->intro, strlen(point->intro) + 1) &&
             hashBytes(hash, map->road[i], (size_t)map->count * sizeof(int));
    }
    if (ok) {
        ok = BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
    }
    if (hash != NULL) {
        BCryptDestroyHash(hash);
    }
    if (algorithm != NULL) {
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    if (!ok) {
        text[0] = '\0';
        return false;
    }
    for (int i = 0; i < 32; i++) {
        /* 一个字节拆成两个十六进制字符。 */
        text[2 * i] = digits[digest[i] / 16];
        text[2 * i + 1] = digits[digest[i] % 16];
    }
    text[64] = '\0';
    return true;
}

static bool readLine(FILE *fp, char line[256]) {
    int ch, length = 0;
    while ((ch = fgetc(fp)) != EOF && ch != '\n') {
        if (ch == 0 || length >= 255) {
            return false;
        }
        line[length++] = (char)ch;
    }
    line[length] = '\0';
    return !ferror(fp) && (ch != EOF || length > 0);
}

static void skipSpaces(const char *line, int *position) {
    while (isspace((unsigned char)line[*position])) {
        (*position)++;
    }
}

/* position 记录当前读到的字符下标，读完一项后留给下一项继续使用。 */
static bool token(const char *line, int *position, char *text, size_t capacity) {
    size_t length = 0;
    skipSpaces(line, position);
    while (line[*position] != '\0' && !isspace((unsigned char)line[*position])) {
        if (length + 1 >= capacity) {
            return false;
        }
        text[length] = line[*position];
        length++;
        (*position)++;
    }
    text[length] = '\0';
    return length > 0;
}

static bool integer(const char *line, int *position, int *number) {
    char *end;
    skipSpaces(line, position);
    errno = 0;
    long value = strtol(line + *position, &end, 10);
    if (end == line + *position || errno == ERANGE || value < INT_MIN || value > INT_MAX ||
        (*end != '\0' && !isspace((unsigned char)*end))) {
        return false;
    }
    *number = (int)value;
    *position = (int)(end - line);
    return true;
}

static bool lineEnd(const char *line, int position) {
    skipSpaces(line, &position);
    return line[position] == '\0';
}

static bool readKindSnapshot(FILE *file, KindSnapshot *snapshot) {
    char line[256];
    if (!readLine(file, line)) {
        return false;
    }
    int position = 0;
    if (!token(line, &position, snapshot->digest, sizeof(snapshot->digest)) ||
        !integer(line, &position, &snapshot->count) || !lineEnd(line, position) ||
        strlen(snapshot->digest) != 64 || snapshot->count < 0 || snapshot->count > MAX_POINTS) {
        return false;
    }
    for (int i = 0; i < snapshot->count; ++i) {
        int kind;
        if (!readLine(file, line)) {
            return false;
        }
        position = 0;
        if (!integer(line, &position, &snapshot->nums[i]) || !integer(line, &position, &kind) ||
            !lineEnd(line, position) || snapshot->nums[i] <= 0 || !validKind(kind)) {
            return false;
        }
        for (int previous = 0; previous < i; ++previous) {
            if (snapshot->nums[previous] == snapshot->nums[i]) {
                return false;
            }
        }
        snapshot->kinds[i] = kind;
    }
    return true;
}

/* 分类文件按编号匹配，不能假设删点补位后数组下标仍与保存时相同。 */
static bool copyMatchingKinds(
    const KindSnapshot *snapshot, const CampusMap *map, int kinds[MAX_POINTS]) {
    for (int i = 0; i < map->count; ++i) {
        int match = 0;
        while (match < snapshot->count && snapshot->nums[match] != map->points[i].num) {
            ++match;
        }
        if (match == snapshot->count) {
            return false;
        }
        kinds[i] = snapshot->kinds[match];
    }
    return true;
}

static bool readKinds(
    const char *path, const CampusMap *map, const char *digest, int kinds[MAX_POINTS]) {
    wchar_t *wide = campusWidePath(path);
    if (wide == NULL) {
        return false;
    }
    FILE *file = _wfopen(wide, L"rb");
    free(wide);
    if (file == NULL) {
        return false;
    }

    char line[256], header[32];
    int versions = 0;
    bool found = false;
    bool valid = readLine(file, line);
    int position = 0;
    if (valid) {
        valid = token(line, &position, header, sizeof(header)) &&
                integer(line, &position, &versions) && lineEnd(line, position) &&
                strcmp(header, "CAMPUS_KINDS_V1") == 0 && versions >= 1 && versions <= 2;
    }
    /* 即使找到匹配快照，也要检查剩余记录，拒绝尾部损坏的数据。 */
    for (int version = 0; valid && version < versions; ++version) {
        KindSnapshot snapshot = {0};
        valid = readKindSnapshot(file, &snapshot);
        if (valid && strcmp(snapshot.digest, digest) == 0 && snapshot.count == map->count &&
            copyMatchingKinds(&snapshot, map, kinds)) {
            found = true;
        }
    }
    int ch;
    while ((ch = fgetc(file)) != EOF) {
        if (!isspace((unsigned char)ch)) {
            valid = false;
        }
    }
    if (ferror(file)) {
        valid = false;
    }
    if (fclose(file) != 0) {
        valid = false;
    }
    return valid && found;
}

typedef struct {
    const KindSnapshot *current;
    const KindSnapshot *old;
} KindWriteContext;

static bool writeSnapshot(FILE *fp, const KindSnapshot *snapshot) {
    if (fprintf(fp, "%s %d\n", snapshot->digest, snapshot->count) < 0) {
        return false;
    }
    for (int i = 0; i < snapshot->count; i++) {
        if (fprintf(fp, "%d %d\n", snapshot->nums[i], snapshot->kinds[i]) < 0) {
            return false;
        }
    }
    return true;
}

static bool writeKindFile(FILE *fp, void *data) {
    const KindWriteContext *context = (const KindWriteContext *)data;
    bool hasOld = context->old->digest[0] != '\0' &&
                  strcmp(context->current->digest, context->old->digest) != 0;
    int count = 1;
    if (hasOld) {
        count = 2;
    }
    if (fprintf(fp, "CAMPUS_KINDS_V1 %d\n", count) <= 0) {
        return false;
    }
    if (!writeSnapshot(fp, context->current)) {
        return false;
    }
    if (hasOld && !writeSnapshot(fp, context->old)) {
        return false;
    }
    return true;
}

CampusService *createCampusService(void) {
    CampusService *service = (CampusService *)calloc(1, sizeof(CampusService));
    if (service != NULL) {
        service->map = initMap();
    }
    return service;
}

void destroyCampusService(CampusService *service) {
    if (service != NULL) {
        free(service->path);
        free(service->kindPath);
        free(service);
    }
}

bool startCampusService(CampusService *service, const char *mapPath) {
    if (service == NULL) {
        return false;
    }
    service->ready = false;
    service->admin = false;
    service->hasUnsavedChanges = false;
    memset(&service->saved, 0, sizeof(service->saved));
    char *path;
    if (mapPath == NULL) {
        path = campusDefaultMapPath();
    } else {
        path = (char *)malloc(strlen(mapPath) + 1);
        if (path != NULL) {
            strcpy(path, mapPath);
        }
    }
    free(service->path);
    free(service->kindPath);
    service->path = path;
    service->kindPath = NULL;
    wchar_t *wide = campusWidePath(path);
    if (wide == NULL) {
        return false;
    }
    free(wide);
    service->kindPath = (char *)malloc(strlen(path) + 7);
    if (service->kindPath == NULL) {
        return false;
    }
    strcpy(service->kindPath, path);
    strcat(service->kindPath, ".kinds");
    if (!loadMapFromFile(&service->map, path)) {
        return false;
    }
    char digest[65];
    if (!digestMap(&service->map, digest)) {
        return false;
    }
    if (!readKinds(service->kindPath, &service->map, digest, service->kinds)) {
        return false;
    }
    strcpy(service->saved.digest, digest);
    service->saved.count = service->map.count;
    for (int i = 0; i < service->map.count; i++) {
        service->saved.nums[i] = service->map.points[i].num;
        service->saved.kinds[i] = service->kinds[i];
    }
    service->ready = true;
    return true;
}

bool loginAdmin(CampusService *service, const char *user, const char *password) {
    if (service == NULL) {
        return false;
    }
    service->admin = service->ready && user != NULL && password != NULL &&
                     strcmp(user, "admin") == 0 && strcmp(password, "admin123") == 0;
    return service->admin;
}

void logoutAdmin(CampusService *service) {
    if (service != NULL) {
        service->admin = false;
    }
}

bool isCampusAdmin(const CampusService *service) {
    return service != NULL && service->admin;
}

bool hasCampusChanges(const CampusService *service) {
    return service != NULL && service->hasUnsavedChanges;
}

const CampusMap *getCampusMap(const CampusService *service) {
    if (service == NULL) {
        return NULL;
    }
    return &service->map;
}

static int servicePointIndex(const CampusService *service, int num) {
    if (service == NULL || !service->ready) {
        return -1;
    }
    for (int i = 0; i < service->map.count; i++) {
        if (service->map.points[i].num == num) {
            return i;
        }
    }
    return -1;
}

int getPointKind(const CampusService *service, int num) {
    int index = servicePointIndex(service, num);
    if (index < 0) {
        return POINT_UNKNOWN;
    }
    return service->kinds[index];
}

int countLandmarks(const CampusService *service) {
    int count = 0;
    if (service != NULL && service->ready) {
        for (int i = 0; i < service->map.count; i++) {
            if (service->kinds[i] == POINT_LANDMARK) {
                count++;
            }
        }
    }
    return count;
}

bool getServicePoint(const CampusService *service, int num, Point *point) {
    int index = servicePointIndex(service, num);
    if (index < 0 || point == NULL) {
        return false;
    }
    *point = service->map.points[index];
    return true;
}

int getAdjacentRoads(const CampusService *service, int num, RoadInfo roads[MAX_POINTS]) {
    int index = servicePointIndex(service, num), count = 0;
    if (index < 0 || roads == NULL) {
        return -1;
    }
    for (int i = 0; i < service->map.count; i++) {
        if (service->map.road[index][i] > 0) {
            roads[count].pointNum = service->map.points[i].num;
            roads[count].meters = service->map.road[index][i];
            count++;
        }
    }
    return count;
}

int addServiceLocation(CampusService *service, Point point, int kind) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    if (!validKind(kind)) {
        return SERVICE_INVALID_KIND;
    }
    if (!addPoint(&service->map, point)) {
        return SERVICE_INVALID_POINT;
    }
    service->kinds[service->map.count - 1] = kind;
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int editServiceLocation(CampusService *service, int num, Point point, int kind) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    if (!validKind(kind)) {
        return SERVICE_INVALID_KIND;
    }
    int index = servicePointIndex(service, num);
    if (index < 0) {
        return SERVICE_INVALID_POINT;
    }
    point.num = service->map.points[index].num;
    if (!validatePoint(&point)) {
        return SERVICE_INVALID_POINT;
    }
    bool moved = point.x != service->map.points[index].x || point.y != service->map.points[index].y;
    int meters[MAX_POINTS] = {0};
    /* 先算完所有受影响路段，任意一段无效都不会移动地点或改动道路。 */
    if (moved) {
        for (int i = 0; i < service->map.count; ++i) {
            if (service->map.road[index][i] <= 0) {
                continue;
            }
            meters[i] = estimateRoadMeters(&point, &service->map.points[i]);
            if (meters[i] <= 0) {
                return SERVICE_INVALID_POINT;
            }
        }
    }
    if (!changeLocationInformation(num, &service->map, point)) {
        return SERVICE_INVALID_POINT;
    }
    if (moved) {
        for (int i = 0; i < service->map.count; ++i) {
            if (meters[i] > 0) {
                service->map.road[index][i] = service->map.road[i][index] = meters[i];
            }
        }
    }
    service->kinds[index] = kind;
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int removeServiceLocation(CampusService *service, int num) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    int index = servicePointIndex(service, num);
    if (index < 0) {
        return SERVICE_INVALID_POINT;
    }
    int last = service->kinds[service->map.count - 1];
    if (!deleteLocation(num, &service->map)) {
        return SERVICE_INVALID_POINT;
    }
    service->kinds[index] = last;
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int createServiceRoad(CampusService *service, int first, int second, int meters) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    if (!addRoad(first, second, meters, &service->map)) {
        return SERVICE_INVALID_ROAD;
    }
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int editServiceRoad(CampusService *service, int first, int second, int meters) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    if (!updateRoadDistance(first, second, &service->map, meters)) {
        return SERVICE_INVALID_ROAD;
    }
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int removeServiceRoad(CampusService *service, int first, int second) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    if (!deleteRoad(first, second, &service->map)) {
        return SERVICE_INVALID_ROAD;
    }
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int estimateServiceRoadMeters(const CampusService *service, int first, int second) {
    int firstIndex = servicePointIndex(service, first),
        secondIndex = servicePointIndex(service, second);
    if (firstIndex < 0 || secondIndex < 0 || firstIndex == secondIndex) {
        return -1;
    }
    return estimateRoadMeters(&service->map.points[firstIndex], &service->map.points[secondIndex]);
}

#define CHAIN_ADD 0
#define CHAIN_RECALCULATE 1
#define CHAIN_DELETE 2

/* 先校验整条链并暂存各段距离，全部有效后统一写入，防止只修改半条路。 */
static int changeRoadChain(CampusService *service, const int *nums, int count, int action) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    if (!nums || count < 2 || count > MAX_POINTS) {
        return SERVICE_INVALID_ROAD;
    }
    int indices[MAX_POINTS], meters[MAX_POINTS], newSegments = 0;
    for (int i = 0; i < count; ++i) {
        indices[i] = servicePointIndex(service, nums[i]);
        if (indices[i] < 0) {
            return SERVICE_INVALID_ROAD;
        }
        for (int j = 0; j < i; ++j) {
            if (indices[j] == indices[i]) {
                return SERVICE_INVALID_ROAD;
            }
        }
        if (i == 0) {
            continue;
        }
        int firstIndex = indices[i - 1], secondIndex = indices[i];
        bool exists = service->map.road[firstIndex][secondIndex] > 0;
        if (!exists) {
            ++newSegments;
        }
        if (action != CHAIN_ADD && !exists) {
            return SERVICE_INVALID_ROAD;
        }
        if (action == CHAIN_DELETE) {
            meters[i] = -1;
        } else {
            meters[i] = estimateRoadMeters(
                &service->map.points[firstIndex], &service->map.points[secondIndex]);
        }
        if (action != CHAIN_DELETE && meters[i] <= 0) {
            return SERVICE_INVALID_ROAD;
        }
    }
    if (action == CHAIN_ADD && newSegments == 0) {
        return SERVICE_INVALID_ROAD;
    }
    for (int i = 1; i < count; ++i) {
        int firstIndex = indices[i - 1], secondIndex = indices[i];
        service->map.road[firstIndex][secondIndex] = meters[i];
        service->map.road[secondIndex][firstIndex] = meters[i];
    }
    service->hasUnsavedChanges = true;
    return SERVICE_OK;
}

int createServiceRoadChain(CampusService *service, const int *nums, int count) {
    return changeRoadChain(service, nums, count, CHAIN_ADD);
}

int recalculateServiceRoadChain(CampusService *service, const int *nums, int count) {
    return changeRoadChain(service, nums, count, CHAIN_RECALCULATE);
}

int removeServiceRoadChain(CampusService *service, const int *nums, int count) {
    return changeRoadChain(service, nums, count, CHAIN_DELETE);
}

int recalculateCampusRoads(CampusService *service) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    for (int i = 0; i < service->map.count; ++i) {
        for (int j = i + 1; j < service->map.count; ++j) {
            if (service->map.road[i][j] > 0 &&
                estimateRoadMeters(&service->map.points[i], &service->map.points[j]) <= 0) {
                return SERVICE_INVALID_ROAD;
            }
        }
    }
    bool any = false;
    for (int i = 0; i < service->map.count; ++i) {
        for (int j = i + 1; j < service->map.count; ++j) {
            if (service->map.road[i][j] <= 0) {
                continue;
            }
            int meters = estimateRoadMeters(&service->map.points[i], &service->map.points[j]);
            if (service->map.road[i][j] != meters) {
                any = true;
            }
            service->map.road[i][j] = service->map.road[j][i] = meters;
        }
    }
    if (any) {
        service->hasUnsavedChanges = true;
    }
    return SERVICE_OK;
}

int saveCampusService(CampusService *service) {
    if (!isCampusAdmin(service)) {
        return SERVICE_NOT_LOGGED_IN;
    }
    KindSnapshot current = {0};
    if (!digestMap(&service->map, current.digest)) {
        return SERVICE_SAVE_FAILED;
    }
    current.count = service->map.count;
    for (int i = 0; i < current.count; i++) {
        current.nums[i] = service->map.points[i].num;
        current.kinds[i] = service->kinds[i];
    }
    /* 先保存新旧两份分类快照，再替换地图；第二步失败仍可读取旧地图及其分类。 */
    KindWriteContext context = {&current, &service->saved};
    if (!campusAtomicWrite(service->kindPath, writeKindFile, &context)) {
        return SERVICE_SAVE_FAILED;
    }
    wchar_t *wide = campusWidePath(service->path);
    DWORD attributes = INVALID_FILE_ATTRIBUTES;
    if (wide != NULL) {
        attributes = GetFileAttributesW(wide);
    }
    free(wide);
    bool exists =
        attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    if (strcmp(current.digest, service->saved.digest) != 0 || !exists) {
        if (!saveMapToFile(&service->map, service->path)) {
            return SERVICE_SAVE_FAILED;
        }
    }
    /* 只有地图和分类都写入成功，才能将内存状态标记为已保存。 */
    service->saved = current;
    service->hasUnsavedChanges = false;
    return SERVICE_OK;
}
