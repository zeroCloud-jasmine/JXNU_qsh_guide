#include "campus_navigation.h"
#include <limits.h>
#include <stddef.h>

/* 日常导航的估算速度，单位 km/h。三种交通方式共用路线。 */
static const double WALKING_SPEED_KMH = 5.0;
static const double BICYCLE_SPEED_KMH = 15.0;
static const double ELECTRIC_BIKE_SPEED_KMH = 20.0;

RouteResult initRouteResult(void) {
    RouteResult value = {0};
    value.totalMeters = -1;
    return value;
}

AllDistancesResult initAllDistancesResult(void) {
    AllDistancesResult value = {0};
    for (int i = 0; i < MAX_POINTS; i++) {
        value.entries[i].meters = -1;
    }
    return value;
}

RouteOptions initRouteOptions(void) {
    RouteOptions value = {0};
    for (int i = 0; i < MAX_ROUTE_OPTIONS; i++) {
        value.routes[i] = initRouteResult();
    }
    return value;
}

static const long long UNREACHABLE_DISTANCE = LLONG_MAX / 4;

typedef struct {
    long long distanceMeters[MAX_POINTS];
    int previousIndex[MAX_POINTS];
} DijkstraState;

// 仅在 validateMap 成功后调用，不修改原有非 const 的查找接口。
static int indexOfNum(int num, const CampusMap *map) {
    for (int i = 0; i < map->count; i++) {
        if (map->points[i].num == num) {
            return i;
        }
    }
    return -1;
}

static int validateStart(int startNum, const CampusMap *map, int *startIndex) {
    if (!validateMap(map)) {
        return NAV_INVALID_MAP;
    }
    *startIndex = indexOfNum(startNum, map);
    if (*startIndex < 0) {
        return NAV_INVALID_START_NUM;
    }
    return NAV_OK;
}

static int validateEndpoints(
    int startNum, int endNum, const CampusMap *map, int *startIndex, int *endIndex) {
    int status = validateStart(startNum, map, startIndex);
    if (status != NAV_OK) {
        return status;
    }
    *endIndex = indexOfNum(endNum, map);
    if (*endIndex < 0) {
        return NAV_INVALID_END_NUM;
    }
    return NAV_OK;
}

/* 只排序下标，不移动地图里的地点，保证邻接矩阵仍然对应原来的地点。 */
static void sortedIndices(const CampusMap *map, int order[MAX_POINTS]) {
    for (int i = 0; i < map->count; i++) {
        order[i] = i;
    }
    for (int i = 0; i < map->count - 1; i++) {
        for (int j = i + 1; j < map->count; j++) {
            if (map->points[order[i]].num > map->points[order[j]].num) {
                int temp = order[i];
                order[i] = order[j];
                order[j] = temp;
            }
        }
    }
}

// 所有查询共享一个矩阵 Dijkstra；仅接受已校验的地图和起点下标。
static int runDijkstra(int startIndex, const CampusMap *map, DijkstraState *state) {
    bool settled[MAX_POINTS] = {0};
    for (int i = 0; i < map->count; i++) {
        state->distanceMeters[i] = UNREACHABLE_DISTANCE;
        state->previousIndex[i] = -1;
    }
    state->distanceMeters[startIndex] = 0;
    for (int step = 0; step < map->count; step++) {
        /* 正权路网中，选出未确定节点里距离最小的一个，再尝试更新邻居。 */
        int currentIndex = -1;
        for (int i = 0; i < map->count; i++) {
            if (settled[i] || state->distanceMeters[i] == UNREACHABLE_DISTANCE) {
                continue;
            }
            if (currentIndex == -1) {
                currentIndex = i;
            } else if (state->distanceMeters[i] < state->distanceMeters[currentIndex]) {
                currentIndex = i;
            } else if (state->distanceMeters[i] == state->distanceMeters[currentIndex] &&
                       map->points[i].num < map->points[currentIndex].num) {
                /* 距离一样时选编号小的点，让每次查询的结果保持一致。 */
                currentIndex = i;
            }
        }
        if (currentIndex < 0) {
            break;
        }
        settled[currentIndex] = true;
        for (int neighborIndex = 0; neighborIndex < map->count; neighborIndex++) {
            int meters = map->road[currentIndex][neighborIndex];
            if (settled[neighborIndex] || meters <= 0) {
                continue;
            }
            if (state->distanceMeters[currentIndex] >= UNREACHABLE_DISTANCE - meters) {
                return NAV_NUMERIC_OVERFLOW;
            }
            long long candidate = state->distanceMeters[currentIndex] + meters;
            // 等长时保留首次前驱；配合按 (距离, 编号) 选点，消除数组顺序影响。
            if (candidate < state->distanceMeters[neighborIndex]) {
                state->distanceMeters[neighborIndex] = candidate;
                state->previousIndex[neighborIndex] = currentIndex;
            }
        }
    }
    return NAV_OK;
}

static RouteResult emptyRoute(int startNum, int endNum, int status) {
    RouteResult result = initRouteResult();
    result.startNum = startNum;
    result.endNum = endNum;
    result.status = status;
    return result;
}

static RouteResult restoreRoute(
    int startIndex, int endIndex, const CampusMap *map, const DijkstraState *state) {
    int startNum = map->points[startIndex].num;
    int endNum = map->points[endIndex].num;
    if (state->distanceMeters[endIndex] == UNREACHABLE_DISTANCE) {
        return emptyRoute(startNum, endNum, NAV_UNREACHABLE);
    }
    /* 前驱从终点指回起点，先逆向收集下标，再反转为对外使用的地点编号。 */
    int reversed[MAX_POINTS] = {0};
    bool visited[MAX_POINTS] = {0};
    int length = 0;
    int currentIndex = endIndex;
    while (true) {
        if (currentIndex < 0 || currentIndex >= map->count || length >= map->count ||
            visited[currentIndex]) {
            return emptyRoute(startNum, endNum, NAV_INTERNAL_ERROR);
        }
        visited[currentIndex] = true;
        reversed[length] = currentIndex;
        length++;
        if (currentIndex == startIndex) {
            break;
        }
        currentIndex = state->previousIndex[currentIndex];
    }
    RouteResult result = emptyRoute(startNum, endNum, NAV_OK);
    result.reachable = true;
    result.length = length;
    result.totalMeters = state->distanceMeters[endIndex];
    for (int i = 0; i < length; i++) {
        int index = reversed[length - 1 - i];
        result.pointNums[i] = map->points[index].num;
    }
    return result;
}

static RouteResult solveRoute(int startIndex, int endIndex, const CampusMap *map) {
    DijkstraState state;
    int status = runDijkstra(startIndex, map, &state);
    if (status != NAV_OK) {
        return emptyRoute(map->points[startIndex].num, map->points[endIndex].num, status);
    }
    return restoreRoute(startIndex, endIndex, map, &state);
}

RouteResult findShortestRoute(int startNum, int endNum, const CampusMap *map) {
    int startIndex = -1, endIndex = -1;
    int status = validateEndpoints(startNum, endNum, map, &startIndex, &endIndex);
    if (status != NAV_OK) {
        return emptyRoute(startNum, endNum, status);
    }
    return solveRoute(startIndex, endIndex, map);
}

static bool sameRoutePrefix(const RouteResult *first, const RouteResult *second, int length) {
    if (first->length < length || second->length < length) {
        return false;
    }
    for (int i = 0; i < length; i++) {
        if (first->pointNums[i] != second->pointNums[i]) {
            return false;
        }
    }
    return true;
}

static bool routeExists(const RouteResult *route, const RouteResult *routes, int count) {
    for (int i = 0; i < count; i++) {
        if (route->length == routes[i].length &&
            sameRoutePrefix(route, &routes[i], route->length)) {
            return true;
        }
    }
    return false;
}

static bool routeComesBefore(const RouteResult *first, const RouteResult *second) {
    if (first->totalMeters != second->totalMeters) {
        return first->totalMeters < second->totalMeters;
    }
    /* 距离相同时按编号序列比较，使相同输入的显示顺序保持一致。 */
    for (int i = 0; i < first->length && i < second->length; i++) {
        if (first->pointNums[i] != second->pointNums[i]) {
            return first->pointNums[i] < second->pointNums[i];
        }
    }
    return first->length < second->length;
}

/* 选择排序：每轮找到剩余路线里最短的一条，放到当前位置。 */
static void sortRoutes(RouteResult *routes, int count) {
    for (int i = 0; i < count - 1; i++) {
        int shortest = i;
        for (int j = i + 1; j < count; j++) {
            if (routeComesBefore(&routes[j], &routes[shortest])) {
                shortest = j;
            }
        }
        if (shortest != i) {
            RouteResult temp = routes[i];
            routes[i] = routes[shortest];
            routes[shortest] = temp;
        }
    }
}

#define MAX_SEARCH_ROUTES 8
#define MAX_LENGTH_PERCENT 130
#define MAX_SHARED_PERCENT 85
#define MAX_CANDIDATES ((MAX_SEARCH_ROUTES - 1) * (MAX_POINTS - 1))

/* 共用的是道路米数，不是节点数量；双向道路的两端顺序可以相反。 */
static long long sharedRoadMeters(
    const RouteResult *first, const RouteResult *second, const CampusMap *map) {
    long long meters = 0;
    for (int i = 1; i < first->length; i++) {
        int a = first->pointNums[i - 1], b = first->pointNums[i];
        for (int j = 1; j < second->length; j++) {
            int c = second->pointNums[j - 1], d = second->pointNums[j];
            if ((a == c && b == d) || (a == d && b == c)) {
                int firstIndex = indexOfNum(a, map), secondIndex = indexOfNum(b, map);
                meters += map->road[firstIndex][secondIndex];
                break;
            }
        }
    }
    return meters;
}

static bool differentEnough(
    const RouteResult *route, const RouteOptions *selected, const CampusMap *map) {
    for (int i = 0; i < selected->count; i++) {
        long long shorter = route->totalMeters;
        if (selected->routes[i].totalMeters < shorter) {
            shorter = selected->routes[i].totalMeters;
        }
        long long shared = sharedRoadMeters(route, &selected->routes[i], map);
        if (shorter > 0 && shared * 100 > shorter * MAX_SHARED_PERCENT) {
            return false;
        }
    }
    return true;
}

static RouteOptions searchRouteOptions(
    int startNum, int endNum, const CampusMap *map, bool recommend) {
    RouteOptions result = initRouteOptions();
    int startIndex = -1, endIndex = -1;
    result.status = validateEndpoints(startNum, endNum, map, &startIndex, &endIndex);
    if (result.status != NAV_OK) {
        return result;
    }
    RouteResult first = solveRoute(startIndex, endIndex, map);
    result.status = first.status;
    if (result.status != NAV_OK) {
        return result;
    }
    result.routes[0] = first;
    result.count = 1;

    /* explored 保存 Yen 按距离找到的路径，包括被推荐规则过滤的路径。
       过滤后仍要从它继续分岔，否则会漏掉后面的合理备选。 */
    RouteResult explored[MAX_SEARCH_ROUTES];
    explored[0] = first;
    int exploredCount = 1;
    int searchLimit = MAX_ROUTE_OPTIONS;
    if (recommend) {
        searchLimit = MAX_SEARCH_ROUTES;
    }
    /* 候选池跨轮保留，每轮最多新增 MAX_POINTS-1 条，最多生成七轮。 */
    RouteResult candidates[MAX_CANDIDATES];
    int candidateCount = 0;
    while (exploredCount < searchLimit && result.count < MAX_ROUTE_OPTIONS) {
        const RouteResult *previous = &explored[exploredCount - 1];
        long long prefixMeters = 0;
        for (int split = 0; split < previous->length - 1; split++) {
            int splitIndex = indexOfNum(previous->pointNums[split], map);
            if (split > 0) {
                int before = indexOfNum(previous->pointNums[split - 1], map);
                prefixMeters += map->road[before][splitIndex];
            }
            /* 只在副本中禁用道路；实际地图和文件始终保持不变。 */
            CampusMap work = *map;
            for (int i = 0; i < split; i++) {
                int index = indexOfNum(previous->pointNums[i], map);
                for (int j = 0; j < map->count; j++) {
                    work.road[index][j] = -1;
                    work.road[j][index] = -1;
                }
                work.road[index][index] = 0;
            }
            /* 前半段相同的已选路线，下一段都暂时禁用，避免再次走出旧路线。 */
            for (int i = 0; i < exploredCount; i++) {
                const RouteResult *chosen = &explored[i];
                if (chosen->length > split + 1 && sameRoutePrefix(previous, chosen, split + 1)) {
                    int next = indexOfNum(chosen->pointNums[split + 1], map);
                    work.road[splitIndex][next] = -1;
                    work.road[next][splitIndex] = -1;
                }
            }
            RouteResult remaining = solveRoute(splitIndex, endIndex, &work);
            if (remaining.status == NAV_UNREACHABLE) {
                continue;
            }
            if (remaining.status != NAV_OK || split + remaining.length > map->count) {
                result = initRouteOptions();
                result.status = NAV_INTERNAL_ERROR;
                return result;
            }
            RouteResult candidate = emptyRoute(startNum, endNum, NAV_OK);
            candidate.reachable = true;
            candidate.length = split + remaining.length;
            candidate.totalMeters = prefixMeters + remaining.totalMeters;
            for (int i = 0; i < split; i++) {
                candidate.pointNums[i] = previous->pointNums[i];
            }
            for (int i = 0; i < remaining.length; i++) {
                candidate.pointNums[split + i] = remaining.pointNums[i];
            }
            if (routeExists(&candidate, explored, exploredCount) ||
                routeExists(&candidate, candidates, candidateCount)) {
                continue;
            }
            if (candidateCount >= MAX_CANDIDATES) {
                result = initRouteOptions();
                result.status = NAV_INTERNAL_ERROR;
                return result;
            }
            candidates[candidateCount] = candidate;
            candidateCount++;
        }
        if (candidateCount == 0) {
            break;
        }
        sortRoutes(candidates, candidateCount);
        RouteResult next = candidates[0];
        if (recommend && next.totalMeters * 100 > first.totalMeters * MAX_LENGTH_PERCENT) {
            break; /* 后续路径只会更长，已无须继续搜索。 */
        }
        for (int i = 1; i < candidateCount; i++) {
            candidates[i - 1] = candidates[i];
        }
        candidateCount--;
        explored[exploredCount] = next;
        exploredCount++;
        if (!recommend || differentEnough(&next, &result, map)) {
            result.routes[result.count] = next;
            result.count++;
        }
    }
    sortRoutes(result.routes, result.count);
    return result;
}

RouteOptions findRouteOptions(int startNum, int endNum, const CampusMap *map) {
    return searchRouteOptions(startNum, endNum, map, false);
}

RouteOptions findRecommendedRoutes(int startNum, int endNum, const CampusMap *map) {
    return searchRouteOptions(startNum, endNum, map, true);
}

AllDistancesResult findAllShortestDistances(int startNum, const CampusMap *map) {
    AllDistancesResult result = initAllDistancesResult();
    result.startNum = startNum;
    int startIndex = -1;
    result.status = validateStart(startNum, map, &startIndex);
    if (result.status != NAV_OK) {
        return result;
    }
    DijkstraState state;
    result.status = runDijkstra(startIndex, map, &state);
    if (result.status != NAV_OK) {
        return result;
    }

    int order[MAX_POINTS] = {0};
    sortedIndices(map, order);
    result.count = map->count;
    for (int i = 0; i < map->count; i++) {
        int index = order[i];
        result.entries[i].pointNum = map->points[index].num;
        result.entries[i].reachable = state.distanceMeters[index] != UNREACHABLE_DISTANCE;
        if (result.entries[i].reachable) {
            result.entries[i].meters = state.distanceMeters[index];
        } else {
            result.entries[i].meters = -1;
        }
    }
    return result;
}

double estimateTravelTime(long long totalMeters, int mode) {
    if (totalMeters < 0) {
        return -1.0;
    }
    double speed;
    if (mode == TRAVEL_WALKING) {
        speed = WALKING_SPEED_KMH;
    } else if (mode == TRAVEL_BICYCLE) {
        speed = BICYCLE_SPEED_KMH;
    } else if (mode == TRAVEL_ELECTRIC_BIKE) {
        speed = ELECTRIC_BIKE_SPEED_KMH;
    } else {
        return -1.0;
    }
    /* 3.6 = 3600 秒 / 1000 米，结果直接返回秒数。 */
    return (double)totalMeters * 3.6 / speed;
}
