#include "campus_navigation.h"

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

// 仅在 validateMap 成功后调用，不修改原有非 const 的查找接口。
static int indexOfNum(int num, const CampusMap *map) {
    for (int i = 0; i < map->count; i++) {
        if (map->points[i].num == num) {
            return i;
        }
    }
    return -1;
}

/* 只排序下标，不移动地图里的地点，保证邻接矩阵仍然对应原来的地点。 */
static void sortPointOrder(const CampusMap *map, int order[MAX_POINTS]) {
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
/* distance[i] 是当前最短距离，-1 表示不可达；previous[i] 是前一个节点的下标。 */
static void runDijkstra(int startIndex, const CampusMap *map, long long distance[MAX_POINTS],
    int previous[MAX_POINTS]) {
    bool confirmed[MAX_POINTS] = {0}; /* 是否已经确定最短距离。 */
    for (int i = 0; i < map->count; i++) {
        distance[i] = -1;
        previous[i] = -1;
    }
    distance[startIndex] = 0;
    for (int step = 0; step < map->count; step++) {
        /* 正权路网中，选出未确定节点里距离最小的一个，再尝试更新邻居。 */
        int currentIndex = -1;
        for (int i = 0; i < map->count; i++) {
            if (confirmed[i] || distance[i] == -1) {
                continue;
            }
            if (currentIndex == -1) {
                currentIndex = i;
            } else if (distance[i] < distance[currentIndex]) {
                currentIndex = i;
            } else if (distance[i] == distance[currentIndex] &&
                       map->points[i].num < map->points[currentIndex].num) {
                /* 距离一样时选编号小的点，让每次查询的结果保持一致。 */
                currentIndex = i;
            }
        }
        if (currentIndex < 0) {
            break;
        }
        confirmed[currentIndex] = true;
        for (int neighborIndex = 0; neighborIndex < map->count; neighborIndex++) {
            int meters = map->road[currentIndex][neighborIndex];
            if (confirmed[neighborIndex] || meters <= 0) {
                continue;
            }
            /* 最多 99 段 int 米数，总距离使用 long long，不会超出范围。 */
            long long candidate = distance[currentIndex] + meters;
            // 等长时保留首次前驱；配合按 (距离, 编号) 选点，消除数组顺序影响。
            if (distance[neighborIndex] == -1 || candidate < distance[neighborIndex]) {
                distance[neighborIndex] = candidate;
                previous[neighborIndex] = currentIndex;
            }
        }
    }
}

static RouteResult emptyRoute(int startNum, int endNum, int status) {
    RouteResult result = initRouteResult();
    result.startNum = startNum;
    result.endNum = endNum;
    result.status = status;
    return result;
}

static RouteResult restoreRoute(int startIndex, int endIndex, const CampusMap *map,
    const long long distance[MAX_POINTS], const int previous[MAX_POINTS]) {
    int startNum = map->points[startIndex].num;
    int endNum = map->points[endIndex].num;
    if (distance[endIndex] == -1) {
        return emptyRoute(startNum, endNum, NAV_UNREACHABLE);
    }
    /* 前驱从终点指回起点，先逆向收集下标，再反转为对外使用的地点编号。 */
    int reversed[MAX_POINTS] = {0};
    int length = 0;
    int currentIndex = endIndex;
    while (true) {
        if (currentIndex < 0 || currentIndex >= map->count || length >= map->count) {
            return emptyRoute(startNum, endNum, NAV_INTERNAL_ERROR);
        }
        reversed[length] = currentIndex;
        length++;
        if (currentIndex == startIndex) {
            break;
        }
        currentIndex = previous[currentIndex];
    }
    RouteResult result = emptyRoute(startNum, endNum, NAV_OK);
    result.reachable = true;
    result.length = length;
    result.totalMeters = distance[endIndex];
    for (int i = 0; i < length; i++) {
        int index = reversed[length - 1 - i];
        result.pointNums[i] = map->points[index].num;
    }
    return result;
}

static RouteResult solveRoute(int startIndex, int endIndex, const CampusMap *map) {
    long long distance[MAX_POINTS];
    int previous[MAX_POINTS];
    runDijkstra(startIndex, map, distance, previous);
    return restoreRoute(startIndex, endIndex, map, distance, previous);
}

RouteResult findShortestRoute(int startNum, int endNum, const CampusMap *map) {
    /* 先检查地图是否合法，再把起终点编号转换成数组下标。 */
    if (!validateMap(map)) {
        return emptyRoute(startNum, endNum, NAV_INVALID_MAP);
    }
    int startIndex = indexOfNum(startNum, map);
    if (startIndex < 0) {
        return emptyRoute(startNum, endNum, NAV_INVALID_START_NUM);
    }
    int endIndex = indexOfNum(endNum, map);
    if (endIndex < 0) {
        return emptyRoute(startNum, endNum, NAV_INVALID_END_NUM);
    }
    return solveRoute(startIndex, endIndex, map);
}

static bool sameFirstPoints(const RouteResult *first, const RouteResult *second, int length) {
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
            sameFirstPoints(route, &routes[i], route->length)) {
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

static bool canRecommendRoute(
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

RouteOptions findRecommendedRoutes(int startNum, int endNum, const CampusMap *map) {
    RouteOptions result = initRouteOptions();
    /* 第一步：先求一条最短路线，同时完成地图和起终点校验。 */
    RouteResult first = findShortestRoute(startNum, endNum, map);
    result.status = first.status;
    if (result.status != NAV_OK) {
        return result;
    }
    int endIndex = indexOfNum(endNum, map);
    result.routes[0] = first;
    result.count = 1;

    /* searchedRoutes 保存已经找到的路径，包括被推荐规则过滤的路径。
       过滤后仍要从它继续分岔，否则会漏掉后面的合理备选。 */
    RouteResult searchedRoutes[MAX_SEARCH_ROUTES];
    searchedRoutes[0] = first;
    int searchedCount = 1;
    /* 候选池跨轮保留，每轮最多新增 MAX_POINTS-1 条，最多生成七轮。 */
    RouteResult candidates[MAX_CANDIDATES];
    int candidateCount = 0;
    /* 例：原路线 1→2→3→4。保留 1→2，禁用 2→3，再求 2 到 4 的走法。
       同时禁止回到 1，避免绕一圈后重复经过旧地点。 */
    while (searchedCount < MAX_SEARCH_ROUTES && result.count < MAX_ROUTE_OPTIONS) {
        const RouteResult *previous = &searchedRoutes[searchedCount - 1];
        long long firstPartMeters = 0;
        for (int split = 0; split < previous->length - 1; split++) {
            int splitIndex = indexOfNum(previous->pointNums[split], map);
            if (split > 0) {
                int before = indexOfNum(previous->pointNums[split - 1], map);
                firstPartMeters += map->road[before][splitIndex];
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
            for (int i = 0; i < searchedCount; i++) {
                const RouteResult *chosen = &searchedRoutes[i];
                if (chosen->length > split + 1 && sameFirstPoints(previous, chosen, split + 1)) {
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
            candidate.totalMeters = firstPartMeters + remaining.totalMeters;
            for (int i = 0; i < split; i++) {
                candidate.pointNums[i] = previous->pointNums[i];
            }
            for (int i = 0; i < remaining.length; i++) {
                candidate.pointNums[split + i] = remaining.pointNums[i];
            }
            if (routeExists(&candidate, searchedRoutes, searchedCount) ||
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
        if (next.totalMeters * 100 > first.totalMeters * MAX_LENGTH_PERCENT) {
            break; /* 后续路径只会更长，已无须继续搜索。 */
        }
        for (int i = 1; i < candidateCount; i++) {
            candidates[i - 1] = candidates[i];
        }
        candidateCount--;
        searchedRoutes[searchedCount] = next;
        searchedCount++;
        if (canRecommendRoute(&next, &result, map)) {
            result.routes[result.count] = next;
            result.count++;
        }
    }
    sortRoutes(result.routes, result.count);
    return result;
}

AllDistancesResult findAllShortestDistances(int startNum, const CampusMap *map) {
    AllDistancesResult result = initAllDistancesResult();
    result.startNum = startNum;
    if (!validateMap(map)) {
        result.status = NAV_INVALID_MAP;
        return result;
    }
    int startIndex = indexOfNum(startNum, map);
    if (startIndex < 0) {
        result.status = NAV_INVALID_START_NUM;
        return result;
    }
    result.status = NAV_OK;
    long long distance[MAX_POINTS];
    int previous[MAX_POINTS];
    runDijkstra(startIndex, map, distance, previous);

    int order[MAX_POINTS] = {0};
    sortPointOrder(map, order);
    result.count = map->count;
    for (int i = 0; i < map->count; i++) {
        int index = order[i];
        result.entries[i].pointNum = map->points[index].num;
        result.entries[i].reachable = distance[index] != -1;
        result.entries[i].meters = distance[index];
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
