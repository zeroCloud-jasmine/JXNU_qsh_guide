#include "../include/graph.h"

#include <cstring>

namespace {

int valid_text(const char* text, int capacity, int allow_empty) {
    if (text == 0 || capacity <= 0) {
        return 0;
    }
    for (int i = 0; i < capacity; ++i) {
        const char value = text[i];
        if (value == '\0') {
            return allow_empty || i > 0;
        }
        if (value == '|' || value == '\r' || value == '\n') {
            return 0;
        }
    }
    return 0;
}

void sort_ids(int values[], int count) {
    for (int i = 1; i < count; ++i) {
        const int value = values[i];
        int position = i - 1;
        while (position >= 0 && values[position] > value) {
            values[position + 1] = values[position];
            --position;
        }
        values[position + 1] = value;
    }
}

int collect_matching_spots(const WeightedGraph* graph, const char* value,
                           int by_category, int spot_ids[], int capacity) {
    if (graph == 0 || capacity < 0 || (capacity > 0 && spot_ids == 0)) {
        return -1;
    }

    int temporary[MAX_SPOTS];
    int count = 0;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (!graph->spots[i].is_active) {
            continue;
        }
        if (value != 0) {
            const char* field = by_category ? graph->spots[i].category
                                            : graph->spots[i].district;
            if (std::strcmp(field, value) != 0) {
                continue;
            }
        }
        temporary[count++] = graph->spots[i].id;
    }

    sort_ids(temporary, count);
    if (capacity < count) {
        return -count;
    }
    for (int i = 0; i < count; ++i) {
        spot_ids[i] = temporary[i];
    }
    return count;
}

void sort_roads(Road roads[], int count) {
    for (int i = 1; i < count; ++i) {
        const Road value = roads[i];
        int position = i - 1;
        while (position >= 0 &&
               (roads[position].from_id > value.from_id ||
                (roads[position].from_id == value.from_id &&
                 roads[position].to_id > value.to_id))) {
            roads[position + 1] = roads[position];
            --position;
        }
        roads[position + 1] = value;
    }
}

}  // namespace

void init_graph(WeightedGraph* graph) {
    if (graph == 0) {
        return;
    }

    std::memset(graph, 0, sizeof(WeightedGraph)); // 清零内存
    for (int i = 0; i < MAX_SPOTS; ++i) {
        for (int j = 0; j < MAX_SPOTS; ++j) {
            graph->distance[i][j] = (i == j) ? 0 : INF;
            graph->travel_time[i][j] = (i == j) ? 0 : INF;
        }
    }
}

int find_spot_index_by_id(const WeightedGraph* graph, int spot_id) {
    if (graph == 0 || spot_id <= 0) {
        return -1;
    }
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (graph->spots[i].is_active && graph->spots[i].id == spot_id) {
            return i;
        }
    }
    return -1;
}

int find_spot_index_by_name(const WeightedGraph* graph, const char* name) {
    if (graph == 0 || name == 0 || name[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (graph->spots[i].is_active &&
            std::strcmp(graph->spots[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

int get_spot_count(const WeightedGraph* graph) {
    return graph == 0 ? 0 : graph->spot_count;
}

const ScenicSpot* get_spot_by_id(const WeightedGraph* graph, int spot_id) {
    const int index = find_spot_index_by_id(graph, spot_id);
    return index < 0 ? 0 : &graph->spots[index];
}

GraphStatus validate_spot(const ScenicSpot* spot) {
    if (spot == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    if (spot->id < 1 || spot->id > 9999) {
        return GRAPH_INVALID_ID;
    }
    if (!valid_text(spot->name, MAX_NAME_LENGTH, 0) ||
        !valid_text(spot->category, MAX_CATEGORY_LENGTH, 0) ||
        !valid_text(spot->district, MAX_DISTRICT_LENGTH, 0) ||
        !valid_text(spot->description, MAX_DESCRIPTION_LENGTH, 0) ||
        !valid_text(spot->image_path, MAX_IMAGE_PATH_LENGTH, 0)) {
        return GRAPH_DATA_ERROR;
    }
    if (spot->map_x < 0 || spot->map_y < 0 ||
        spot->map_x > 10000 || spot->map_y > 10000) {
        return GRAPH_DATA_ERROR;
    }
    return GRAPH_OK;
}

GraphStatus add_spot(WeightedGraph* graph, const ScenicSpot* spot) {
    if (graph == 0 || spot == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    const GraphStatus validation = validate_spot(spot);
    if (validation != GRAPH_OK) {
        return validation;
    }
    if (find_spot_index_by_id(graph, spot->id) >= 0) {
        return GRAPH_DUPLICATE_ID;
    }
    if (find_spot_index_by_name(graph, spot->name) >= 0) {
        return GRAPH_DUPLICATE_NAME;
    }
    if (graph->spot_count >= MAX_SPOTS) {
        return GRAPH_CAPACITY_FULL;
    }

    int empty_index = -1;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (!graph->spots[i].is_active) {
            empty_index = i;
            break;
        }
    }
    if (empty_index < 0) {
        return GRAPH_CAPACITY_FULL;
    }

    graph->spots[empty_index] = *spot;
    graph->spots[empty_index].is_active = 1;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        graph->distance[empty_index][i] = (empty_index == i) ? 0 : INF;
        graph->distance[i][empty_index] = (empty_index == i) ? 0 : INF;
        graph->travel_time[empty_index][i] = (empty_index == i) ? 0 : INF;
        graph->travel_time[i][empty_index] = (empty_index == i) ? 0 : INF;
    }
    ++graph->spot_count;
    return GRAPH_OK;
}

GraphStatus update_spot(WeightedGraph* graph, int spot_id,
                        const ScenicSpot* replacement) {
    if (graph == 0 || replacement == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    const int index = find_spot_index_by_id(graph, spot_id);
    if (index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }
    if (replacement->id != spot_id) {
        return GRAPH_INVALID_ID;
    }
    const GraphStatus validation = validate_spot(replacement);
    if (validation != GRAPH_OK) {
        return validation;
    }
    const int name_index = find_spot_index_by_name(graph, replacement->name);
    if (name_index >= 0 && name_index != index) {
        return GRAPH_DUPLICATE_NAME;
    }

    graph->spots[index] = *replacement;
    graph->spots[index].is_active = 1;
    return GRAPH_OK;
}

GraphStatus remove_spot(WeightedGraph* graph, int spot_id,
                        int* removed_road_count) {
    if (graph == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    const int index = find_spot_index_by_id(graph, spot_id);
    if (index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }

    int removed = 0;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (i != index && graph->distance[index][i] < INF) {
            ++removed;
        }
        graph->distance[index][i] = (index == i) ? 0 : INF;
        graph->distance[i][index] = (index == i) ? 0 : INF;
        graph->travel_time[index][i] = (index == i) ? 0 : INF;
        graph->travel_time[i][index] = (index == i) ? 0 : INF;
    }
    std::memset(&graph->spots[index], 0, sizeof(ScenicSpot));
    --graph->spot_count;
    if (removed_road_count != 0) {
        *removed_road_count = removed;
    }
    return GRAPH_OK;
}

int collect_all_spots(const WeightedGraph* graph, int spot_ids[], int capacity) {
    return collect_matching_spots(graph, 0, 0, spot_ids, capacity);
}

int filter_spots_by_category(const WeightedGraph* graph, const char* category,
                             int spot_ids[], int capacity) {
    if (category == 0 || category[0] == '\0') {
        return -1;
    }
    return collect_matching_spots(graph, category, 1, spot_ids, capacity);
}

int filter_spots_by_district(const WeightedGraph* graph, const char* district,
                             int spot_ids[], int capacity) {
    if (district == 0 || district[0] == '\0') {
        return -1;
    }
    return collect_matching_spots(graph, district, 0, spot_ids, capacity);
}

GraphStatus validate_road(const WeightedGraph* graph, const Road* road) {
    if (graph == 0 || road == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    if (road->from_id == road->to_id) {
        return GRAPH_SELF_LOOP;
    }
    if (find_spot_index_by_id(graph, road->from_id) < 0 ||
        find_spot_index_by_id(graph, road->to_id) < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }
    if (road->distance_m < 1 || road->distance_m > 1000000 ||
        road->time_min < 1 || road->time_min > 10000 ||
        road->distance_m >= INF || road->time_min >= INF) {
        return GRAPH_INVALID_WEIGHT;
    }
    return GRAPH_OK;
}

GraphStatus add_road(WeightedGraph* graph, const Road* road) {
    const GraphStatus validation = validate_road(graph, road);
    if (validation != GRAPH_OK) {
        return validation;
    }
    const int from_index = find_spot_index_by_id(graph, road->from_id);
    const int to_index = find_spot_index_by_id(graph, road->to_id);
    if (graph->distance[from_index][to_index] < INF) {
        return GRAPH_DUPLICATE_ROAD;
    }

    graph->distance[from_index][to_index] = road->distance_m;
    graph->distance[to_index][from_index] = road->distance_m;
    graph->travel_time[from_index][to_index] = road->time_min;
    graph->travel_time[to_index][from_index] = road->time_min;
    return GRAPH_OK;
}

GraphStatus update_road(WeightedGraph* graph, int from_id, int to_id,
                        int distance_m, int time_min) {
    Road road = {from_id, to_id, distance_m, time_min};
    const GraphStatus validation = validate_road(graph, &road);
    if (validation != GRAPH_OK) {
        return validation;
    }
    const int from_index = find_spot_index_by_id(graph, from_id);
    const int to_index = find_spot_index_by_id(graph, to_id);
    if (graph->distance[from_index][to_index] >= INF) {
        return GRAPH_ROAD_NOT_FOUND;
    }

    graph->distance[from_index][to_index] = distance_m;
    graph->distance[to_index][from_index] = distance_m;
    graph->travel_time[from_index][to_index] = time_min;
    graph->travel_time[to_index][from_index] = time_min;
    return GRAPH_OK;
}

GraphStatus remove_road(WeightedGraph* graph, int from_id, int to_id) {
    if (graph == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    if (from_id == to_id) {
        return GRAPH_SELF_LOOP;
    }
    const int from_index = find_spot_index_by_id(graph, from_id);
    const int to_index = find_spot_index_by_id(graph, to_id);
    if (from_index < 0 || to_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }
    if (graph->distance[from_index][to_index] >= INF) {
        return GRAPH_ROAD_NOT_FOUND;
    }

    graph->distance[from_index][to_index] = INF;
    graph->distance[to_index][from_index] = INF;
    graph->travel_time[from_index][to_index] = INF;
    graph->travel_time[to_index][from_index] = INF;
    return GRAPH_OK;
}

int has_direct_road(const WeightedGraph* graph, int from_id, int to_id) {
    if (graph == 0 || from_id == to_id) {
        return 0;
    }
    const int from_index = find_spot_index_by_id(graph, from_id);
    const int to_index = find_spot_index_by_id(graph, to_id);
    return from_index >= 0 && to_index >= 0 &&
           graph->distance[from_index][to_index] < INF &&
           graph->travel_time[from_index][to_index] < INF;
}

GraphStatus get_direct_road(const WeightedGraph* graph, int from_id, int to_id,
                            Road* road) {
    if (graph == 0 || road == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    const int from_index = find_spot_index_by_id(graph, from_id);
    const int to_index = find_spot_index_by_id(graph, to_id);
    if (from_index < 0 || to_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }
    if (!has_direct_road(graph, from_id, to_id)) {
        return GRAPH_ROAD_NOT_FOUND;
    }
    road->from_id = from_id;
    road->to_id = to_id;
    road->distance_m = graph->distance[from_index][to_index];
    road->time_min = graph->travel_time[from_index][to_index];
    return GRAPH_OK;
}

int collect_all_roads(const WeightedGraph* graph, Road roads[], int capacity) {
    if (graph == 0 || capacity < 0 || (capacity > 0 && roads == 0)) {
        return -1;
    }
    Road temporary[MAX_SPOTS * (MAX_SPOTS - 1) / 2];
    int count = 0;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (!graph->spots[i].is_active) {
            continue;
        }
        for (int j = i + 1; j < MAX_SPOTS; ++j) {
            if (!graph->spots[j].is_active || graph->distance[i][j] >= INF) {
                continue;
            }
            Road road;
            if (graph->spots[i].id < graph->spots[j].id) {
                road.from_id = graph->spots[i].id;
                road.to_id = graph->spots[j].id;
            } else {
                road.from_id = graph->spots[j].id;
                road.to_id = graph->spots[i].id;
            }
            road.distance_m = graph->distance[i][j];
            road.time_min = graph->travel_time[i][j];
            temporary[count++] = road;
        }
    }
    sort_roads(temporary, count);
    if (capacity < count) {
        return -count;
    }
    for (int i = 0; i < count; ++i) {
        roads[i] = temporary[i];
    }
    return count;
}

const char* graph_status_message(GraphStatus status) {
    switch (status) {
        case GRAPH_OK: return "操作成功";
        case GRAPH_INVALID_ARGUMENT: return "参数无效";
        case GRAPH_INVALID_ID: return "景点编号无效";
        case GRAPH_SPOT_NOT_FOUND: return "景点不存在";
        case GRAPH_DUPLICATE_ID: return "景点编号重复";
        case GRAPH_DUPLICATE_NAME: return "景点名称重复";
        case GRAPH_CAPACITY_FULL: return "景点容量已满";
        case GRAPH_ROAD_NOT_FOUND: return "道路不存在";
        case GRAPH_DUPLICATE_ROAD: return "道路已存在";
        case GRAPH_SELF_LOOP: return "不允许景点连接自身";
        case GRAPH_INVALID_WEIGHT: return "道路距离或时间无效";
        case GRAPH_BUFFER_TOO_SMALL: return "结果缓冲区不足";
        case GRAPH_UNREACHABLE: return "两个景点不可达";
        case GRAPH_DATA_ERROR: return "数据格式或内容无效";
        default: return "未知错误";
    }
}
