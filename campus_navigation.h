#pragma once
#include "campus.h"

/* status 使用以下整数常量；未查询与查询失败分开记录。 */
#define NAV_NOT_COMPUTED 0
#define NAV_OK 1
#define NAV_INVALID_MAP 2
#define NAV_INVALID_START_NUM 3
#define NAV_INVALID_END_NUM 4
#define NAV_UNREACHABLE 5
#define NAV_NUMERIC_OVERFLOW 6
#define NAV_INTERNAL_ERROR 7

/* 交通方式使用 int，界面与控制台共用这些名称。 */
#define TRAVEL_WALKING 0
#define TRAVEL_BICYCLE 1
#define TRAVEL_ELECTRIC_BIKE 2

typedef struct {
    int status;
    int startNum;
    int endNum;
    bool reachable;
    int pointNums[MAX_POINTS];
    int length;
    long long totalMeters;
} RouteResult;

typedef struct {
    int pointNum;
    bool reachable;
    long long meters;
} DistanceEntry;

typedef struct {
    int status;
    int startNum;
    DistanceEntry entries[MAX_POINTS];
    int count;
} AllDistancesResult;

#define MAX_ROUTE_OPTIONS 3

typedef struct {
    int status;
    RouteResult routes[MAX_ROUTE_OPTIONS];
    int count;
} RouteOptions;

/* 初始化时，未计算的距离设为 -1。 */
RouteResult initRouteResult(void);
AllDistancesResult initAllDistancesResult(void);
RouteOptions initRouteOptions(void);

/* length 为节点数，失败时空路线、totalMeters=-1。 */
RouteResult findShortestRoute(int startNum, int endNum, const CampusMap *map);
/* Yen 调用 Dijkstra 生成不重复、无环的路线，按总米数返回最多三条。
   不足三条按实际数量返回；同点只有一条 0 米路线；查询不修改地图。 */
RouteOptions findRouteOptions(int startNum, int endNum, const CampusMap *map);
/* 推荐查询最多考察前 8 条无环路径，始终保留最短路线；备选最多多走 30%，
   与已推荐路线的共用米数不超过较短路线的 85%，最终返回最多三条。 */
RouteOptions findRecommendedRoutes(int startNum, int endNum, const CampusMap *map);
/* 包含不可达条目（false/-1），整体仍可为 NAV_OK；按编号排序。
   reachable 也用于管理员连通检查，count 是全部节点数。 */
AllDistancesResult findAllShortestDistances(int startNum, const CampusMap *map);
/* 返回预计秒数；距离或交通方式无效时返回 -1。
   步行 5、自行车 15、电动车 20 km/h，速度集中定义在实现文件中。 */
double estimateTravelTime(long long totalMeters, int mode);
