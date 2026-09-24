#ifndef NANCHANG_GUIDE_GRAPH_H
#define NANCHANG_GUIDE_GRAPH_H

const int MAX_SPOTS = 20; // 固定容量20个
const int MAX_NAME_LENGTH = 64;
const int MAX_CATEGORY_LENGTH = 32;
const int MAX_DISTRICT_LENGTH = 32;
const int MAX_DESCRIPTION_LENGTH = 512;
const int MAX_IMAGE_PATH_LENGTH = 128;
const int INF = 0x3f3f3f3f; // 表示无连通

enum GraphStatus {
    GRAPH_OK = 0,
    GRAPH_INVALID_ARGUMENT,
    GRAPH_INVALID_ID,
    GRAPH_SPOT_NOT_FOUND,
    GRAPH_DUPLICATE_ID,
    GRAPH_DUPLICATE_NAME,
    GRAPH_CAPACITY_FULL,
    GRAPH_ROAD_NOT_FOUND,
    GRAPH_DUPLICATE_ROAD,
    GRAPH_SELF_LOOP,
    GRAPH_INVALID_WEIGHT,
    GRAPH_BUFFER_TOO_SMALL,
    GRAPH_UNREACHABLE,
    GRAPH_DATA_ERROR
};

// landscape
struct ScenicSpot {
    int id;
    char name[MAX_NAME_LENGTH];
    char category[MAX_CATEGORY_LENGTH]; // 类别
    char district[MAX_DISTRICT_LENGTH]; // 区域
    char description[MAX_DESCRIPTION_LENGTH]; // 介绍
    char image_path[MAX_IMAGE_PATH_LENGTH]; // 图片路径
    int map_x;
    int map_y;
    int is_active; // 是否有效
};

struct Road {
    int from_id; //起点
    int to_id; // 终点
    int distance_m;
    int time_min;
};

struct WeightedGraph {
    ScenicSpot spots[MAX_SPOTS];
    int spot_count;
    int distance[MAX_SPOTS][MAX_SPOTS];
    int travel_time[MAX_SPOTS][MAX_SPOTS];
};

// initial
void init_graph(WeightedGraph* graph);
int find_spot_index_by_id(const WeightedGraph* graph, int spot_id);
int find_spot_index_by_name(const WeightedGraph* graph, const char* name);
int get_spot_count(const WeightedGraph* graph);
const ScenicSpot* get_spot_by_id(const WeightedGraph* graph, int spot_id);
GraphStatus validate_spot(const ScenicSpot* spot);
GraphStatus add_spot(WeightedGraph* graph, const ScenicSpot* spot);
GraphStatus update_spot(WeightedGraph* graph, int spot_id, const ScenicSpot* replacement);
GraphStatus remove_spot(WeightedGraph* graph, int spot_id, int* removed_road_count);
int collect_all_spots(const WeightedGraph* graph, int spot_ids[], int capacity);
int filter_spots_by_category(const WeightedGraph* graph, const char* category, int spot_ids[], int capacity);
int filter_spots_by_district(const WeightedGraph* graph, const char* district, int spot_ids[], int capacity);
GraphStatus validate_road(const WeightedGraph* graph, const Road* road);
GraphStatus add_road(WeightedGraph* graph, const Road* road);
GraphStatus update_road(WeightedGraph* graph, int from_id, int to_id, int distance_m, int time_min);
GraphStatus remove_road(WeightedGraph* graph, int from_id, int to_id);
int has_direct_road(const WeightedGraph* graph, int from_id, int to_id);
GraphStatus get_direct_road(const WeightedGraph* graph, int from_id, int to_id, Road* road);
int collect_all_roads(const WeightedGraph* graph, Road roads[], int capacity);
const char* graph_status_message(GraphStatus status);

#endif
