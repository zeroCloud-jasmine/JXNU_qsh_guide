#pragma once
#include "campus.h"

/* 地点分类同时用于文件记录，数值保持不变。 */
#define POINT_UNKNOWN -1
#define POINT_LANDMARK 0
#define POINT_JUNCTION 1

/* 修改操作返回 int：SERVICE_OK（0）表示成功，其他常量表示失败原因。 */
#define SERVICE_OK 0
#define SERVICE_NOT_LOGGED_IN 1
#define SERVICE_INVALID_POINT 2
#define SERVICE_INVALID_ROAD 3
#define SERVICE_INVALID_KIND 4
#define SERVICE_SAVE_FAILED 5

typedef struct {
    int pointNum;
    int meters;
} RoadInfo;

/* 业务状态在实现文件中定义，页面通过普通函数操作，不能直接改登录标记。 */
typedef struct CampusService CampusService;

/* 生命周期与启动读取。mapPath 为 NULL 时使用 EXE 所在目录。
   startCampusService 返回 true 表示读取完成，false 表示失败。 */
CampusService *createCampusService(void);
void destroyCampusService(CampusService *service);
bool startCampusService(CampusService *service, const char *mapPath);

/* 管理员登录只保存在内存中，重新启动后需要再次登录。 */
bool loginAdmin(CampusService *service, const char *user, const char *password);
void logoutAdmin(CampusService *service);
bool isCampusAdmin(const CampusService *service);

/* 只读地图查询；返回地点编号，不向界面暴露分类数组的下标。 */
bool hasCampusChanges(const CampusService *service);
const CampusMap *getCampusMap(const CampusService *service);
int getPointKind(const CampusService *service, int num);
int countLandmarks(const CampusService *service);
bool getServicePoint(const CampusService *service, int num, Point *point);
int getAdjacentRoads(const CampusService *service, int num, RoadInfo roads[MAX_POINTS]);

/* 以下修改操作由业务层统一检查登录权限，失败时不改动地图。 */
int addServiceLocation(CampusService *service, Point point, int kind);
int editServiceLocation(CampusService *service, int num, Point point, int kind);
int removeServiceLocation(CampusService *service, int num);
int createServiceRoad(CampusService *service, int first, int second, int meters);
int editServiceRoad(CampusService *service, int first, int second, int meters);
int removeServiceRoad(CampusService *service, int first, int second);
/* 同一物理路段只保存一次；不同道路通过不同途经节点链表示。
   整条链预先校验，失败不修改。新增复用共有路段，但至少要有一段新路。 */
int estimateServiceRoadMeters(const CampusService *service, int first, int second);
int createServiceRoadChain(CampusService *service, const int *nums, int count);
int recalculateServiceRoadChain(CampusService *service, const int *nums, int count);
int removeServiceRoadChain(CampusService *service, const int *nums, int count);
int recalculateCampusRoads(CampusService *service);

/* 地图与分类均写入成功才清除未保存标记；失败仍可重试。 */
int saveCampusService(CampusService *service);
