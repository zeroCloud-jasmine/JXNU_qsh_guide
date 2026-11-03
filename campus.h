#pragma once

#include <stdbool.h>

#define MAX_POINTS 100
#define CAMPUS_IMAGE_WIDTH 1575
#define CAMPUS_IMAGE_HEIGHT 1191
/* 沿用原底图校准比例；导航坐标始终使用原图像素，不受显示缩放影响。 */
#define CAMPUS_METERS_PER_PIXEL 0.478411963

typedef struct {
    int num;
    char name[100];
    int x;
    int y;
    char intro[100];
} Point;

typedef struct {
    Point points[MAX_POINTS];
    int count;
    int road[MAX_POINTS][MAX_POINTS];
} CampusMap;

CampusMap initMap(void);

// 编号为正整数，不要求连续；100 限制的是地点数量。
// 名称和介绍使用 UTF-8，最多 99 字节，不允许换行；名称不能为空。
bool validatePoint(const Point *point);
/* 曼哈顿像素距离乘比例，四舍五入到米；同坐标或参数无效返回 -1。 */
int estimateRoadMeters(const Point *first, const Point *second);
bool validateMap(const CampusMap *map);

bool addPoint(CampusMap *map, Point point);
int findIndexByNum(int num1, CampusMap *map);
bool addRoad(int num1, int num2, int dis, CampusMap *map);
bool deleteRoad(int num1, int num2, CampusMap *map);
bool updateRoadDistance(int num1, int num2, CampusMap *map, int dis);
bool findRoad(int num, CampusMap *map);
bool inquiryLocation(int num, CampusMap *map);
bool changeLocationInformation(int num, CampusMap *map, Point point);
bool deleteLocation(int num, CampusMap *map);
int countRoad(CampusMap *map);
bool saveMap(CampusMap *map);
bool loadMap(CampusMap *map);

// 默认读写 EXE 所在目录的 campus.txt，不依赖当前工作目录。
// 以下接口接受 UTF-8 路径，可指定地图文件位置。
// 保存失败保留原文件；读取失败保留原地图。
bool saveMapToFile(CampusMap *map, const char *path);
bool loadMapFromFile(CampusMap *map, const char *path);
