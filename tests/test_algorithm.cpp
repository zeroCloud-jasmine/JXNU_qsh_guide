#include "../include/algorithm.h"
#include "../include/storage.h"

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

int failures = 0;

void set_text(char* destination, int capacity, const char* source) {
#ifdef _MSC_VER
    strncpy_s(destination, capacity, source, _TRUNCATE);
#else
    std::strncpy(destination, source, capacity - 1);
    destination[capacity - 1] = '\0';
#endif
}

void check(int condition, const char* message) {
    if (condition) {
        std::printf("[PASS] %s\n", message);
    } else {
        std::printf("[FAIL] %s\n", message);
        ++failures;
    }
}

ScenicSpot make_spot(int id, const char* name) {
    ScenicSpot spot;
    std::memset(&spot, 0, sizeof(spot));
    spot.id = id;
    set_text(spot.name, MAX_NAME_LENGTH, name);
    set_text(spot.category, MAX_CATEGORY_LENGTH, "测试类别");
    set_text(spot.district, MAX_DISTRICT_LENGTH, "测试区域");
    set_text(spot.description, MAX_DESCRIPTION_LENGTH, "人工可验证测试点");
    set_text(spot.image_path, MAX_IMAGE_PATH_LENGTH,
             "assets/spots/test.jpg");
    spot.map_x = id * 20;
    spot.map_y = id * 15;
    spot.is_active = 1;
    return spot;
}

void add_test_road(WeightedGraph* graph, int from, int to,
                   int distance, int time) {
    Road road = {from, to, distance, time};
    check(add_road(graph, &road) == GRAPH_OK, "添加测试道路");
}

void build_test_graph(WeightedGraph* graph) {
    init_graph(graph);
    const char* names[] = {"A", "B", "C", "D", "E", "F"};
    for (int i = 0; i < 6; ++i) {
        const ScenicSpot spot = make_spot(i + 1, names[i]);
        check(add_spot(graph, &spot) == GRAPH_OK, "添加测试景点");
    }
    add_test_road(graph, 1, 2, 4, 8);
    add_test_road(graph, 1, 3, 2, 12);
    add_test_road(graph, 2, 4, 5, 5);
    add_test_road(graph, 3, 4, 1, 20);
    add_test_road(graph, 4, 5, 3, 3);
    add_test_road(graph, 2, 5, 20, 1);
}

int same_sequence(const int actual[], const int expected[], int count) {
    for (int i = 0; i < count; ++i) {
        if (actual[i] != expected[i]) {
            return 0;
        }
    }
    return 1;
}

void test_graph_management() {
    WeightedGraph graph;
    build_test_graph(&graph);
    check(graph.spot_count == 6, "景点数量正确");
    check(has_direct_road(&graph, 1, 2), "无向道路可查询");

    Road duplicate = {2, 1, 4, 8};
    check(add_road(&graph, &duplicate) == GRAPH_DUPLICATE_ROAD,
          "反向重复道路被拒绝");

    ScenicSpot duplicate_id = make_spot(1, "新名称");
    check(add_spot(&graph, &duplicate_id) == GRAPH_DUPLICATE_ID,
          "重复景点编号被拒绝");
    ScenicSpot duplicate_name = make_spot(99, "A");
    check(add_spot(&graph, &duplicate_name) == GRAPH_DUPLICATE_NAME,
          "重复景点名称被拒绝");
    Road self_loop = {1, 1, 10, 2};
    check(add_road(&graph, &self_loop) == GRAPH_SELF_LOOP,
          "道路自环被拒绝");
    Road missing_endpoint = {1, 99, 10, 2};
    check(add_road(&graph, &missing_endpoint) == GRAPH_SPOT_NOT_FOUND,
          "不存在的道路端点被拒绝");

    int removed_roads = 0;
    check(remove_spot(&graph, 4, &removed_roads) == GRAPH_OK,
          "删除景点成功");
    check(removed_roads == 3, "删除景点同步统计相关道路");
    check(!has_direct_road(&graph, 2, 4) &&
          !has_direct_road(&graph, 3, 4) &&
          !has_direct_road(&graph, 4, 5),
          "删除景点清除全部相关道路");
    check(get_spot_by_id(&graph, 5) != 0,
          "删除景点不影响其他稳定编号");
}

void test_traversals() {
    WeightedGraph graph;
    build_test_graph(&graph);
    TraversalResult result;

    const int expected_dfs[] = {1, 2, 4, 3, 5, 6};
    check(depth_first_traversal(&graph, 1, &result) == GRAPH_OK,
          "DFS 执行成功");
    check(result.count == 6 && result.component_count == 2 &&
          same_sequence(result.spot_ids, expected_dfs, 6),
          "DFS 顺序和不连通分量正确");

    const int expected_bfs[] = {1, 2, 3, 4, 5, 6};
    check(breadth_first_traversal(&graph, 1, &result) == GRAPH_OK,
          "BFS 执行成功");
    check(result.count == 6 && result.component_count == 2 &&
          same_sequence(result.spot_ids, expected_bfs, 6),
          "BFS 顺序和不连通分量正确");
}

void verify_path_mode(const WeightedGraph* graph, WeightMode mode,
                      int expected_cost, const int expected_ids[],
                      int expected_count) {
    DijkstraResult dijkstra_result;
    PathResult dijkstra_path;
    check(dijkstra(graph, 1, mode, &dijkstra_result) == GRAPH_OK,
          "Dijkstra 执行成功");
    check(build_dijkstra_path(graph, &dijkstra_result, 5,
                              &dijkstra_path) == GRAPH_OK,
          "Dijkstra 路线还原成功");
    check(dijkstra_path.primary_cost == expected_cost &&
          dijkstra_path.count == expected_count &&
          same_sequence(dijkstra_path.spot_ids, expected_ids,
                        expected_count),
          "Dijkstra 最短代价与路线正确");

    FloydResult floyd_result;
    PathResult floyd_path;
    check(floyd(graph, mode, &floyd_result) == GRAPH_OK,
          "Floyd 执行成功");
    check(build_floyd_path(graph, &floyd_result, 1, 5,
                           &floyd_path) == GRAPH_OK,
          "Floyd 路线还原成功");
    check(floyd_path.primary_cost == dijkstra_path.primary_cost &&
          floyd_path.count == dijkstra_path.count &&
          same_sequence(floyd_path.spot_ids, dijkstra_path.spot_ids,
                        dijkstra_path.count),
          "Floyd 与 Dijkstra 结果一致");
}

void test_shortest_paths() {
    WeightedGraph graph;
    build_test_graph(&graph);

    const int distance_path[] = {1, 3, 4, 5};
    verify_path_mode(&graph, WEIGHT_DISTANCE, 6, distance_path, 4);
    const int time_path[] = {1, 2, 5};
    verify_path_mode(&graph, WEIGHT_TIME, 9, time_path, 3);
    verify_path_mode(&graph, WEIGHT_HOPS, 2, time_path, 3);

    DijkstraResult dijkstra_result;
    PathResult path;
    check(dijkstra(&graph, 1, WEIGHT_DISTANCE, &dijkstra_result) == GRAPH_OK,
          "不可达测试的 Dijkstra 执行成功");
    check(build_dijkstra_path(&graph, &dijkstra_result, 6, &path) ==
              GRAPH_UNREACHABLE && path.count == 0,
          "Dijkstra 正确处理不可达景点");
    check(build_dijkstra_path(&graph, &dijkstra_result, 1, &path) == GRAPH_OK &&
          path.count == 1 && path.primary_cost == 0 &&
          path.total_distance_m == 0 && path.total_time_min == 0,
          "起点等于终点时返回零代价单点路线");

    FloydResult floyd_result;
    check(floyd(&graph, WEIGHT_DISTANCE, &floyd_result) == GRAPH_OK,
          "不可达测试的 Floyd 执行成功");
    check(build_floyd_path(&graph, &floyd_result, 1, 6, &path) ==
              GRAPH_UNREACHABLE && path.count == 0,
          "Floyd 正确处理不可达景点");
}

int graphs_equal(const WeightedGraph* left, const WeightedGraph* right) {
    if (left->spot_count != right->spot_count) {
        return 0;
    }
    int ids[MAX_SPOTS];
    const int count = collect_all_spots(left, ids, MAX_SPOTS);
    if (count < 0) {
        return 0;
    }
    for (int i = 0; i < count; ++i) {
        const ScenicSpot* a = get_spot_by_id(left, ids[i]);
        const ScenicSpot* b = get_spot_by_id(right, ids[i]);
        if (a == 0 || b == 0 || std::strcmp(a->name, b->name) != 0 ||
            std::strcmp(a->category, b->category) != 0 ||
            std::strcmp(a->district, b->district) != 0 ||
            std::strcmp(a->description, b->description) != 0 ||
            std::strcmp(a->image_path, b->image_path) != 0 ||
            a->map_x != b->map_x || a->map_y != b->map_y) {
            return 0;
        }
    }
    Road left_roads[MAX_SPOTS * (MAX_SPOTS - 1) / 2];
    Road right_roads[MAX_SPOTS * (MAX_SPOTS - 1) / 2];
    const int left_count = collect_all_roads(
        left, left_roads, MAX_SPOTS * (MAX_SPOTS - 1) / 2);
    const int right_count = collect_all_roads(
        right, right_roads, MAX_SPOTS * (MAX_SPOTS - 1) / 2);
    if (left_count != right_count || left_count < 0) {
        return 0;
    }
    for (int i = 0; i < left_count; ++i) {
        if (left_roads[i].from_id != right_roads[i].from_id ||
            left_roads[i].to_id != right_roads[i].to_id ||
            left_roads[i].distance_m != right_roads[i].distance_m ||
            left_roads[i].time_min != right_roads[i].time_min) {
            return 0;
        }
    }
    return 1;
}

void test_storage() {
    WeightedGraph graph;
    build_test_graph(&graph);
    StorageError error;
    const char* temporary_directory = "tests/test-runtime-temp";
    check(save_graph_files(temporary_directory, &graph, &error) == STORAGE_OK,
          "图数据保存成功");

    WeightedGraph loaded;
    check(load_graph_files("tests/test-runtime-temp/spots.txt",
                           "tests/test-runtime-temp/roads.txt",
                           &loaded, &error) == STORAGE_OK,
          "图数据重新加载成功");
    check(graphs_equal(&graph, &loaded), "保存后重新加载的数据一致");

    std::remove("tests/test-runtime-temp/spots.txt");
    std::remove("tests/test-runtime-temp/roads.txt");
#ifdef _WIN32
    _rmdir(temporary_directory);
#else
    rmdir(temporary_directory);
#endif
}

void write_text_file(const char* path, const char* content) {
    FILE* file = 0;
#ifdef _MSC_VER
    fopen_s(&file, path, "wb");
#else
    file = std::fopen(path, "wb");
#endif
    if (file == 0) {
        check(0, "创建错误数据文件");
        return;
    }
    std::fputs(content, file);
    std::fclose(file);
}

void remove_test_directory(const char* directory) {
    char spots_path[256];
    char roads_path[256];
    std::snprintf(spots_path, sizeof(spots_path), "%s/spots.txt", directory);
    std::snprintf(roads_path, sizeof(roads_path), "%s/roads.txt", directory);
    std::remove(spots_path);
    std::remove(roads_path);
#ifdef _WIN32
    _rmdir(directory);
#else
    rmdir(directory);
#endif
}

void test_storage_errors_and_fallback() {
    WeightedGraph original;
    build_test_graph(&original);
    WeightedGraph target = original;
    StorageError error;
    check(load_graph_files("tests/not-exist/spots.txt",
                           "tests/not-exist/roads.txt", &target, &error) ==
              STORAGE_FILE_NOT_FOUND,
          "缺失数据文件返回明确错误");
    check(graphs_equal(&original, &target),
          "加载失败时不覆盖调用者现有图");

    const char* runtime_directory = "tests/test-fallback-runtime";
    const char* default_directory = "tests/test-fallback-default";
    check(save_graph_files(runtime_directory, &original, &error) == STORAGE_OK,
          "准备运行数据组");
    check(save_graph_files(default_directory, &original, &error) == STORAGE_OK,
          "准备默认数据组");
    write_text_file("tests/test-fallback-runtime/roads.txt",
                    "1|99|100|10\n");

    WeightedGraph loaded;
    int used_default = 0;
    check(load_startup_graph(runtime_directory, default_directory, &loaded,
                             &used_default, &error) == STORAGE_OK,
          "运行数据损坏时成功回退默认数据");
    check(used_default == 1 && graphs_equal(&original, &loaded),
          "默认数据回退结果正确");

    remove_test_directory(runtime_directory);
    remove_test_directory(default_directory);
}

void test_default_data() {
    WeightedGraph graph;
    StorageError error;
    check(load_graph_files("data/default/spots.txt", "data/default/roads.txt",
                           &graph, &error) == STORAGE_OK,
          "正式默认数据可以加载");
    check(graph.spot_count == 12, "正式数据包含 12 个景点");
    Road roads[MAX_SPOTS * (MAX_SPOTS - 1) / 2];
    check(collect_all_roads(&graph, roads,
                            MAX_SPOTS * (MAX_SPOTS - 1) / 2) == 25,
          "正式数据包含 25 条道路");
}

}  // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    test_graph_management();
    test_traversals();
    test_shortest_paths();
    test_storage();
    test_storage_errors_and_fallback();
    test_default_data();

    if (failures == 0) {
        std::printf("\n全部测试通过。\n");
        return 0;
    }
    std::printf("\n共有 %d 项测试失败。\n", failures);
    return 1;
}
