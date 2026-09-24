#include "../include/interface.h"

#include "../include/storage.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

const int INPUT_LENGTH = 1024;

int read_line(const char* prompt, char buffer[], int capacity) {
    if (prompt != 0) {
        std::printf("%s", prompt);
    }
    if (buffer == 0 || capacity <= 1 ||
        std::fgets(buffer, capacity, stdin) == 0) {
        return 0;
    }
    char* newline = std::strchr(buffer, '\n');
    if (newline != 0) {
        *newline = '\0';
    } else {
        int value = 0;
        while ((value = std::getchar()) != '\n' && value != EOF) {
        }
    }
    const int length = static_cast<int>(std::strlen(buffer));
    if (length > 0 && buffer[length - 1] == '\r') {
        buffer[length - 1] = '\0';
    }
    return 1;
}

int parse_int(const char* text, int* value) {
    if (text == 0 || value == 0 || text[0] == '\0') {
        return 0;
    }
    char* end = 0;
    const long parsed = std::strtol(text, &end, 10);
    while (end != 0 && (*end == ' ' || *end == '\t')) {
        ++end;
    }
    if (end == text || end == 0 || *end != '\0' ||
        parsed < -2147483647L || parsed > 2147483647L) {
        return 0;
    }
    *value = static_cast<int>(parsed);
    return 1;
}

int read_int(const char* prompt, int* value) {
    char input[64];
    if (!read_line(prompt, input, sizeof(input))) {
        return 0;
    }
    if (!parse_int(input, value)) {
        std::printf("输入必须是整数。\n");
        return 0;
    }
    return 1;
}

int copy_input(char destination[], int capacity, const char* source) {
    const int length = static_cast<int>(std::strlen(source));
    if (length == 0 || length >= capacity) {
        return 0;
    }
    std::memcpy(destination, source, length + 1);
    return 1;
}

void print_spot(const ScenicSpot* spot) {
    if (spot == 0) {
        return;
    }
    std::printf("[%d] %s | %s | %s | 坐标(%d,%d)\n",
                spot->id, spot->name, spot->category, spot->district,
                spot->map_x, spot->map_y);
    std::printf("    简介：%s\n", spot->description);
    std::printf("    图片：%s\n", spot->image_path);
}

void list_spots(const WeightedGraph* graph) {
    int mode = 0;
    if (!read_int("显示方式：1-全部 2-按类别 3-按区域：", &mode)) {
        return;
    }
    int ids[MAX_SPOTS];
    int count = 0;
    char value[128];
    if (mode == 1) {
        count = collect_all_spots(graph, ids, MAX_SPOTS);
    } else if (mode == 2) {
        if (!read_line("类别：", value, sizeof(value))) {
            return;
        }
        count = filter_spots_by_category(graph, value, ids, MAX_SPOTS);
    } else if (mode == 3) {
        if (!read_line("区域：", value, sizeof(value))) {
            return;
        }
        count = filter_spots_by_district(graph, value, ids, MAX_SPOTS);
    } else {
        std::printf("无效选项。\n");
        return;
    }
    if (count < 0) {
        std::printf("无法收集景点列表。\n");
        return;
    }
    if (count == 0) {
        std::printf("没有符合条件的景点。\n");
        return;
    }
    std::printf("共 %d 个景点：\n", count);
    for (int i = 0; i < count; ++i) {
        print_spot(get_spot_by_id(graph, ids[i]));
    }
}

void query_spot(const WeightedGraph* graph) {
    int mode = 0;
    if (!read_int("查询方式：1-编号 2-完整名称：", &mode)) {
        return;
    }
    const ScenicSpot* spot = 0;
    if (mode == 1) {
        int id = 0;
        if (!read_int("景点编号：", &id)) {
            return;
        }
        spot = get_spot_by_id(graph, id);
    } else if (mode == 2) {
        char name[MAX_NAME_LENGTH];
        if (!read_line("景点名称：", name, sizeof(name))) {
            return;
        }
        const int index = find_spot_index_by_name(graph, name);
        if (index >= 0) {
            spot = &graph->spots[index];
        }
    } else {
        std::printf("无效选项。\n");
        return;
    }
    if (spot == 0) {
        std::printf("未找到景点。\n");
    } else {
        print_spot(spot);
    }
}

int read_spot_fields(ScenicSpot* spot, int fixed_id) {
    if (spot == 0) {
        return 0;
    }
    std::memset(spot, 0, sizeof(ScenicSpot));
    if (fixed_id > 0) {
        spot->id = fixed_id;
    } else if (!read_int("景点编号（1-9999）：", &spot->id)) {
        return 0;
    }

    char input[INPUT_LENGTH];
    if (!read_line("名称：", input, sizeof(input)) ||
        !copy_input(spot->name, MAX_NAME_LENGTH, input) ||
        !read_line("类别：", input, sizeof(input)) ||
        !copy_input(spot->category, MAX_CATEGORY_LENGTH, input) ||
        !read_line("区域：", input, sizeof(input)) ||
        !copy_input(spot->district, MAX_DISTRICT_LENGTH, input) ||
        !read_line("简介：", input, sizeof(input)) ||
        !copy_input(spot->description, MAX_DESCRIPTION_LENGTH, input) ||
        !read_line("图片相对路径：", input, sizeof(input)) ||
        !copy_input(spot->image_path, MAX_IMAGE_PATH_LENGTH, input) ||
        !read_int("地图 x 坐标：", &spot->map_x) ||
        !read_int("地图 y 坐标：", &spot->map_y)) {
        std::printf("字段为空、过长或格式错误。\n");
        return 0;
    }
    spot->is_active = 1;
    return 1;
}

void manage_spots(WeightedGraph* graph, InterfaceState* state) {
    int action = 0;
    if (!read_int("景点管理：1-添加 2-修改 3-删除：", &action)) {
        return;
    }
    GraphStatus status = GRAPH_INVALID_ARGUMENT;
    if (action == 1) {
        ScenicSpot spot;
        if (!read_spot_fields(&spot, 0)) {
            return;
        }
        status = add_spot(graph, &spot);
    } else if (action == 2) {
        int id = 0;
        if (!read_int("要修改的景点编号：", &id)) {
            return;
        }
        if (get_spot_by_id(graph, id) == 0) {
            std::printf("景点不存在。\n");
            return;
        }
        ScenicSpot replacement;
        if (!read_spot_fields(&replacement, id)) {
            return;
        }
        status = update_spot(graph, id, &replacement);
    } else if (action == 3) {
        int id = 0;
        if (!read_int("要删除的景点编号：", &id)) {
            return;
        }
        int removed_roads = 0;
        status = remove_spot(graph, id, &removed_roads);
        if (status == GRAPH_OK) {
            std::printf("同步删除 %d 条相关道路。\n", removed_roads);
        }
    } else {
        std::printf("无效选项。\n");
        return;
    }
    std::printf("%s\n", graph_status_message(status));
    if (status == GRAPH_OK) {
        state->data_dirty = 1;
        clear_route_state(state);
    }
}

void list_roads(const WeightedGraph* graph) {
    Road roads[MAX_SPOTS * (MAX_SPOTS - 1) / 2];
    const int count = collect_all_roads(
        graph, roads, MAX_SPOTS * (MAX_SPOTS - 1) / 2);
    if (count < 0) {
        std::printf("无法收集道路。\n");
        return;
    }
    if (count == 0) {
        std::printf("当前没有道路。\n");
        return;
    }
    std::printf("共 %d 条无向道路：\n", count);
    for (int i = 0; i < count; ++i) {
        const ScenicSpot* from = get_spot_by_id(graph, roads[i].from_id);
        const ScenicSpot* to = get_spot_by_id(graph, roads[i].to_id);
        std::printf("%d(%s) <-> %d(%s)：%d 米，%d 分钟\n",
                    roads[i].from_id, from == 0 ? "?" : from->name,
                    roads[i].to_id, to == 0 ? "?" : to->name,
                    roads[i].distance_m, roads[i].time_min);
    }
}

void manage_roads(WeightedGraph* graph, InterfaceState* state) {
    int action = 0;
    if (!read_int("道路管理：1-添加 2-修改 3-删除 4-查询：", &action)) {
        return;
    }
    Road road;
    if (!read_int("起点景点编号：", &road.from_id) ||
        !read_int("终点景点编号：", &road.to_id)) {
        return;
    }
    GraphStatus status = GRAPH_INVALID_ARGUMENT;
    if (action == 1 || action == 2) {
        if (!read_int("距离（米）：", &road.distance_m) ||
            !read_int("预计时间（分钟）：", &road.time_min)) {
            return;
        }
        status = action == 1
            ? add_road(graph, &road)
            : update_road(graph, road.from_id, road.to_id,
                          road.distance_m, road.time_min);
    } else if (action == 3) {
        status = remove_road(graph, road.from_id, road.to_id);
    } else if (action == 4) {
        status = get_direct_road(graph, road.from_id, road.to_id, &road);
        if (status == GRAPH_OK) {
            std::printf("存在直接道路：%d 米，%d 分钟。\n",
                        road.distance_m, road.time_min);
        }
    } else {
        std::printf("无效选项。\n");
        return;
    }
    std::printf("%s\n", graph_status_message(status));
    if (status == GRAPH_OK && action != 4) {
        state->data_dirty = 1;
        clear_route_state(state);
    }
}

void print_traversal(const TraversalResult* result) {
    std::printf("遍历顺序：");
    int next_component = 1;
    for (int i = 0; i < result->count; ++i) {
        if (next_component < result->component_count &&
            i == result->component_start[next_component]) {
            std::printf(" | ");
            ++next_component;
        } else if (i > 0) {
            std::printf(" -> ");
        }
        std::printf("%d", result->spot_ids[i]);
    }
    std::printf("\n连通分量数：%d（%s）\n", result->component_count,
                result->component_count > 1 ? "图不连通" : "图连通");
}

void run_traversal(const WeightedGraph* graph, int use_depth_first) {
    int start_id = 0;
    if (!read_int("起始景点编号：", &start_id)) {
        return;
    }
    TraversalResult result;
    const GraphStatus status = use_depth_first
        ? depth_first_traversal(graph, start_id, &result)
        : breadth_first_traversal(graph, start_id, &result);
    if (status != GRAPH_OK) {
        std::printf("%s\n", graph_status_message(status));
        return;
    }
    print_traversal(&result);
}

int read_route_request(int* start_id, int* end_id, WeightMode* mode) {
    int selected_mode = 0;
    if (!read_int("起点编号：", start_id) ||
        !read_int("终点编号：", end_id) ||
        !read_int("策略：1-距离最短 2-时间最短 3-道路段数最少：",
                  &selected_mode)) {
        return 0;
    }
    if (selected_mode < 1 || selected_mode > 3) {
        std::printf("无效策略。\n");
        return 0;
    }
    *mode = static_cast<WeightMode>(selected_mode - 1);
    return 1;
}

void print_path(const WeightedGraph* graph, WeightMode mode,
                const PathResult* path) {
    std::printf("策略：%s\n路线：", weight_mode_name(mode));
    for (int i = 0; i < path->count; ++i) {
        const ScenicSpot* spot = get_spot_by_id(graph, path->spot_ids[i]);
        if (i > 0) {
            std::printf(" -> ");
        }
        std::printf("%d(%s)", path->spot_ids[i],
                    spot == 0 ? "?" : spot->name);
    }
    std::printf("\n策略代价：%d；总距离：%d 米；预计时间：%d 分钟。\n",
                path->primary_cost, path->total_distance_m,
                path->total_time_min);
}

void run_shortest_path(const WeightedGraph* graph, InterfaceState* state,
                       int use_floyd) {
    int start_id = 0;
    int end_id = 0;
    WeightMode mode = WEIGHT_DISTANCE;
    if (!read_route_request(&start_id, &end_id, &mode)) {
        return;
    }
    clear_route_state(state);
    GraphStatus status = GRAPH_OK;
    if (use_floyd) {
        FloydResult result;
        status = floyd(graph, mode, &result);
        if (status == GRAPH_OK) {
            status = build_floyd_path(
                graph, &result, start_id, end_id, &state->current_path);
        }
    } else {
        DijkstraResult result;
        status = dijkstra(graph, start_id, mode, &result);
        if (status == GRAPH_OK) {
            status = build_dijkstra_path(
                graph, &result, end_id, &state->current_path);
        }
    }
    if (status != GRAPH_OK) {
        clear_route_state(state);
        std::printf("%s\n", graph_status_message(status));
        return;
    }
    state->start_id = start_id;
    state->end_id = end_id;
    state->mode = mode;
    print_path(graph, mode, &state->current_path);
}

int save_data(const WeightedGraph* graph, InterfaceState* state) {
    StorageError error;
    const StorageStatus status = save_graph_files("data/runtime", graph, &error);
    if (status != STORAGE_OK) {
        std::printf("保存失败：%s", storage_status_message(status));
        if (error.message[0] != '\0') {
            std::printf("（%s）", error.message);
        }
        std::printf("\n");
        return 0;
    }
    state->data_dirty = 0;
    std::printf("数据已保存到 data/runtime/。\n");
    return 1;
}

void print_menu() {
    std::printf("\n========== 南昌市景点查询及模拟导航系统 ==========\n");
    std::printf("1. 显示/筛选景点\n");
    std::printf("2. 查询景点\n");
    std::printf("3. 景点管理\n");
    std::printf("4. 显示全部道路\n");
    std::printf("5. 道路管理\n");
    std::printf("6. DFS 深度优先遍历\n");
    std::printf("7. BFS 广度优先遍历\n");
    std::printf("8. Dijkstra 路线查询\n");
    std::printf("9. Floyd 路线查询\n");
    std::printf("10. 保存运行数据\n");
    std::printf("0. 退出\n");
}

}  // namespace

void init_interface_state(InterfaceState* state) {
    if (state == 0) {
        return;
    }
    std::memset(state, 0, sizeof(InterfaceState));
    state->selected_spot_id = -1;
    state->start_id = -1;
    state->end_id = -1;
    state->mode = WEIGHT_DISTANCE;
    clear_route_state(state);
}

void clear_route_state(InterfaceState* state) {
    if (state == 0) {
        return;
    }
    state->start_id = -1;
    state->end_id = -1;
    state->current_path.count = 0;
    state->current_path.primary_cost = INF;
    state->current_path.total_distance_m = INF;
    state->current_path.total_time_min = INF;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        state->current_path.spot_ids[i] = -1;
    }
}

int run_console_interface(WeightedGraph* graph) {
    if (graph == 0) {
        return 1;
    }
    InterfaceState state;
    init_interface_state(&state);
    int running = 1;
    while (running) {
        print_menu();
        int choice = -1;
        if (!read_int("请选择：", &choice)) {
            if (std::feof(stdin)) {
                break;
            }
            continue;
        }
        switch (choice) {
            case 1: list_spots(graph); break;
            case 2: query_spot(graph); break;
            case 3: manage_spots(graph, &state); break;
            case 4: list_roads(graph); break;
            case 5: manage_roads(graph, &state); break;
            case 6: run_traversal(graph, 1); break;
            case 7: run_traversal(graph, 0); break;
            case 8: run_shortest_path(graph, &state, 0); break;
            case 9: run_shortest_path(graph, &state, 1); break;
            case 10: save_data(graph, &state); break;
            case 0:
                if (state.data_dirty) {
                    int save_choice = 0;
                    if (!read_int("存在未保存修改：1-保存并退出 2-放弃并退出 0-取消：",
                                  &save_choice)) {
                        break;
                    }
                    if (save_choice == 1 && save_data(graph, &state)) {
                        running = 0;
                    } else if (save_choice == 2) {
                        running = 0;
                    }
                } else {
                    running = 0;
                }
                break;
            default: std::printf("无效选项。\n"); break;
        }
    }
    return 0;
}

int run_graphical_interface(WeightedGraph* graph) {
    (void)graph;
    std::printf("EasyX 图形界面将在第 6～7 周接入。\n");
    return 1;
}
