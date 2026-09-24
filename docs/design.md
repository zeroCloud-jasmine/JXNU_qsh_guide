# 总体设计与公共接口说明

| 项目         | 内容                            |
| ------------ | ------------------------------- |
| 文档版本     | v0.2.0                          |
| 状态         | 第 4 周控制台原型已实现         |
| 对应需求基线 | `docs/requirements.md` v0.1.1 |
| 更新日期     | 2026-09-24                      |

## 1. 设计目标

本文档记录模块边界、核心数据表示和公共函数约定。第 4 周控制台原型已经按此设计完成图管理、图算法、文本持久化和控制台整合；EasyX 界面仍按第 6～7 周计划暂缓。

设计重点：

- 对外使用稳定景点 ID，对内通过固定数组槽位和邻接矩阵运算。
- 所有图修改集中在 `graph` 模块，保证无向边和删除清理的一致性。
- 算法不依赖 EasyX、文件格式或控制台输入。
- 文件先加载到临时图，通过整组校验后再替换当前图。
- UI 只维护交互状态和绘制，不直接修改核心数据。

## 2. 模块与依赖

```text
main
 ├── interface ──> graph
 │      ├────────> algorithm ──> graph
 │      └────────> storage   ──> graph
 └── （控制台验收入口可直接调用 graph / algorithm / storage）

tests ──> graph + algorithm + storage
```

禁止的依赖：

- `graph` 调用 `algorithm`、`storage` 或任何 EasyX 函数。
- `algorithm` 读写文件、处理鼠标消息或输出界面文本。
- `storage` 调用 UI。
- `interface` 直接写入邻接矩阵。
- 测试程序必须链接正式 EasyX 界面才能运行。

## 3. 文件职责

| 文件                         | 职责                                              |
| ---------------------------- | ------------------------------------------------- |
| `include/graph.h`          | 容量、错误码、景点/道路/图结构及图管理声明        |
| `include/algorithm.h`      | 权值模式、遍历结果、最短路结果和算法声明          |
| `include/storage.h`        | 文件加载、保存和错误定位声明                      |
| `include/interface.h`      | EasyX 界面入口及最小界面状态声明                  |
| `src/graph.cpp`            | 图初始化、ID 映射、景点管理、道路管理             |
| `src/algorithm.cpp`        | DFS、BFS、Dijkstra、Floyd、路径还原和路线累计     |
| `src/storage.cpp`          | 单行解析、整组校验、默认/运行数据加载和保存       |
| `src/interface.cpp`        | 第 6 周前的简单入口；图形阶段再按需要拆分 UI 文件 |
| `tests/test_algorithm.cpp` | 固定小图的无 EasyX 自动/半自动断言测试            |

图形化阶段如 `interface.cpp` 接近 300 行或多人需要同时修改，应按职责拆为 `ui_common.cpp`、`ui_map.cpp`、`ui_panel.cpp`、`ui_admin.cpp`，由 `interface.cpp` 负责组装。

## 4. 第一版公共常量与数据结构

以下内容对应已经落盘的首版公共接口。实际编译时以 `include/` 中的头文件为准；中文字段容量按 UTF-8 字节数计算，写入时必须预留结尾 `\0`。

```cpp
// graph.h

const int MAX_SPOTS = 20;
const int MAX_NAME_LENGTH = 64;
const int MAX_CATEGORY_LENGTH = 32;
const int MAX_DISTRICT_LENGTH = 32;
const int MAX_DESCRIPTION_LENGTH = 512;
const int MAX_IMAGE_PATH_LENGTH = 128;
const int INF = 0x3f3f3f3f;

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

struct ScenicSpot {
    int id;
    char name[MAX_NAME_LENGTH];
    char category[MAX_CATEGORY_LENGTH];
    char district[MAX_DISTRICT_LENGTH];
    char description[MAX_DESCRIPTION_LENGTH];
    char image_path[MAX_IMAGE_PATH_LENGTH];
    int map_x;
    int map_y;
    int is_active;
};

struct Road {
    int from_id;
    int to_id;
    int distance_m;
    int time_min;
};

struct WeightedGraph {
    ScenicSpot spots[MAX_SPOTS];
    int spot_count;
    int distance[MAX_SPOTS][MAX_SPOTS];
    int travel_time[MAX_SPOTS][MAX_SPOTS];
};
```

`spot_count` 仅表示有效槽位数量。删除后数组中可以有空槽，因此所有遍历都必须检查 `is_active`，不能用 `0..spot_count-1` 假设数据连续。

```cpp
// algorithm.h

enum WeightMode {
    WEIGHT_DISTANCE = 0,
    WEIGHT_TIME,
    WEIGHT_HOPS
};

struct TraversalResult {
    int spot_ids[MAX_SPOTS];
    int count;
    int component_start[MAX_SPOTS];
    int component_count;
};

struct PathResult {
    int spot_ids[MAX_SPOTS];
    int count;
    int primary_cost;
    int total_distance_m;
    int total_time_min;
};

struct DijkstraResult {
    int start_index;
    int cost[MAX_SPOTS];
    int predecessor[MAX_SPOTS];
};

struct FloydResult {
    int cost[MAX_SPOTS][MAX_SPOTS];
    int next[MAX_SPOTS][MAX_SPOTS];
};
```

算法内部结果中的前驱和 `next` 保存数组槽位，最终 `PathResult` 对外输出稳定景点 ID。`primary_cost` 表示所选策略的代价；另外两个总计始终沿还原后的路线重新累加。

```cpp
// storage.h

const int MAX_ERROR_MESSAGE_LENGTH = 256;

enum StorageStatus {
    STORAGE_OK = 0,
    STORAGE_FILE_NOT_FOUND,
    STORAGE_OPEN_FAILED,
    STORAGE_READ_FAILED,
    STORAGE_WRITE_FAILED,
    STORAGE_FORMAT_ERROR,
    STORAGE_VALIDATION_ERROR
};

struct StorageError {
    StorageStatus status;
    int line_number;
    char message[MAX_ERROR_MESSAGE_LENGTH];
};
```

## 5. 第一版公共函数接口

### 5.1 `graph` 模块

```cpp
void init_graph(WeightedGraph* graph);

int find_spot_index_by_id(const WeightedGraph* graph, int spot_id);
int find_spot_index_by_name(const WeightedGraph* graph, const char* name);
int get_spot_count(const WeightedGraph* graph);
const ScenicSpot* get_spot_by_id(const WeightedGraph* graph, int spot_id);

GraphStatus validate_spot(const ScenicSpot* spot);
GraphStatus add_spot(WeightedGraph* graph, const ScenicSpot* spot);
GraphStatus update_spot(WeightedGraph* graph, int spot_id,
                        const ScenicSpot* replacement);
GraphStatus remove_spot(WeightedGraph* graph, int spot_id,
                        int* removed_road_count);

int collect_all_spots(const WeightedGraph* graph, int spot_ids[], int capacity);
int filter_spots_by_category(const WeightedGraph* graph, const char* category,
                             int spot_ids[], int capacity);
int filter_spots_by_district(const WeightedGraph* graph, const char* district,
                             int spot_ids[], int capacity);

GraphStatus validate_road(const WeightedGraph* graph, const Road* road);
GraphStatus add_road(WeightedGraph* graph, const Road* road);
GraphStatus update_road(WeightedGraph* graph, int from_id, int to_id,
                        int distance_m, int time_min);
GraphStatus remove_road(WeightedGraph* graph, int from_id, int to_id);
int has_direct_road(const WeightedGraph* graph, int from_id, int to_id);
GraphStatus get_direct_road(const WeightedGraph* graph, int from_id, int to_id,
                            Road* road);
int collect_all_roads(const WeightedGraph* graph, Road roads[], int capacity);
```

接口约定：

- 所有指针参数先判空；所有写操作先校验后修改。
- `update_spot` 中 `replacement->id` 必须等于 `spot_id`，第一版不支持修改稳定 ID。
- 收集函数返回所需/实际数量的精确定义应在头文件冻结时统一；建议容量不足时返回负的所需数量，避免额外动态内存。
- `collect_all_roads` 只扫描矩阵上三角，每条无向边输出一次。

### 5.2 `algorithm` 模块

```cpp
GraphStatus depth_first_traversal(const WeightedGraph* graph, int start_id,
                                  TraversalResult* result);
GraphStatus breadth_first_traversal(const WeightedGraph* graph, int start_id,
                                    TraversalResult* result);

GraphStatus dijkstra(const WeightedGraph* graph, int start_id,
                     WeightMode mode, DijkstraResult* result);
GraphStatus build_dijkstra_path(const WeightedGraph* graph,
                                const DijkstraResult* dijkstra_result,
                                int end_id, PathResult* path);

GraphStatus floyd(const WeightedGraph* graph, WeightMode mode,
                  FloydResult* result);
GraphStatus build_floyd_path(const WeightedGraph* graph,
                             const FloydResult* floyd_result,
                             int start_id, int end_id, PathResult* path);

GraphStatus calculate_path_totals(const WeightedGraph* graph,
                                  PathResult* path);
```

接口约定：

- `WeightMode` 统一选择距离、时间或每条边代价 1，避免复制三套算法。
- `dijkstra` 和 `floyd` 只处理计算，不直接打印。
- 路径还原失败时先把 `PathResult.count` 置 0，防止 UI 显示上次结果。
- 访问邻接点时按景点 ID 升序选择，以获得确定的遍历和并列路径结果。
- `calculate_path_totals` 根据最终 ID 序列查边并累计双指标，可检查路径内部一致性。

### 5.3 `storage` 模块

```cpp
StorageStatus load_graph_files(const char* spots_path, const char* roads_path,
                               WeightedGraph* graph, StorageError* error);
StorageStatus load_startup_graph(const char* runtime_directory,
                                 const char* default_directory,
                                 WeightedGraph* graph,
                                 int* used_default_data,
                                 StorageError* error);
StorageStatus save_graph_files(const char* runtime_directory,
                               const WeightedGraph* graph,
                               StorageError* error);
```

接口约定：

- `load_graph_files` 必须在局部临时图上解析和校验，成功后才复制给调用者。
- `load_startup_graph` 实现“运行数据整组优先、默认数据整组回退、最后空图”的启动策略。
- 路径由 `main` 或界面入口传入，模块内不拼接绝对路径。
- 存储错误既有枚举状态，也有行号和适合展示的简短信息。

### 5.4 `interface` 模块

```cpp
struct InterfaceState {
    int selected_spot_id;
    int start_id;
    int end_id;
    WeightMode mode;
    PathResult current_path;
    int selecting_start;
    int selecting_end;
    int data_dirty;
};

void init_interface_state(InterfaceState* state);
void clear_route_state(InterfaceState* state);
int run_console_interface(WeightedGraph* graph);
int run_graphical_interface(WeightedGraph* graph);
```

EasyX 的窗口、图片和颜色类型尽量留在 UI 源文件内部，不放进 `graph.h`、`algorithm.h` 或 `storage.h`。若后续拆分 UI，应把只供 UI 使用的声明放到独立 UI 头文件，不扩大核心头文件依赖。

## 6. 关键设计决策

### 6.1 ID 与槽位分离

文件和 UI 使用稳定 ID；算法使用 0～19 的槽位下标。所有模块通过 `find_spot_index_by_id` 转换。这样删除时无需移动数组或邻接矩阵，能满足“不因删除重排 ID”的要求。

### 6.2 两个邻接矩阵

距离和时间分别存放，二者使用相同的边存在性。新增、修改、删除都在一个图管理函数中同步两个矩阵的两个方向。最少道路段策略不建立第三个矩阵，而是在遇到有效边时返回代价 1。

### 6.3 固定数组上的确定顺序

删除后槽位顺序可能不同于 ID 顺序。为了让三台电脑和多次运行的测试结果一致，遍历和算法选取下一节点时按景点 ID 升序处理。最多 20 个节点，可用简单扫描完成，无需 STL 排序。

### 6.4 成组加载

景点和道路是一个不可分割的数据组。直接向当前图逐行写入会留下半成品，因此加载函数应使用局部 `WeightedGraph candidate`，全部校验成功后整体赋值给目标图。

### 6.5 错误报告

核心图和算法使用统一 `GraphStatus`，存储使用带文件语义的 `StorageStatus`。核心模块不弹窗、不打印固定文案；控制台或 EasyX 根据状态决定展示形式。

## 7. 建议的小型算法测试图

自动测试已经建立一张 6 点人工图，包含：

- A—B、A—C、B—D、C—D、D—E、B—E，另有孤立点 F。
- 距离权值与时间权值刻意设置为不同最优路线。
- 至少一组等代价路线。
- 可直接手算 A 到 E 的距离最短、时间最短和最少道路段路线。

测试期望值采用人工可验证常量：距离最短 A—C—D—E 为 6，时间最短 A—B—E 为 9，道路段数最少 A—B—E 为 2。仍应由另一名成员交叉复核，不使用待测程序自身生成标准答案。

## 8. 接口冻结前检查清单

- `MAX_SPOTS`、文本容量、ID/权值范围与需求基线一致。
- 三个核心头文件均不包含 EasyX 头文件。
- 结构体只在一个公共头文件中定义，不在测试或源文件重复定义。
- 所有可能失败的写操作都有可区分的返回状态。
- 路径、遍历和收集结果均有显式容量，不依赖动态内存。
- 起点等于终点、不可达和空图的输出结构已规定。
- 头文件变化已通知其他两名成员并完成快速评审。
- 首版接口冻结后再分别进入 `module/graph`、`module/algorithm` 和 `module/console-test` 开发。

## 9. 暂缓决定

- UI 拆分文件的最终数量和按钮布局，待三台电脑完成 EasyX 最小窗口验证后确定。
- 是否为类别和区域使用 `enum`，待正式数据词表稳定后决定；为便于文件扩展，首版结构先保存字符串。
- 控制台菜单和 EasyX 管理表单是否复用同一套输入辅助函数，待第 5～6 周接口评审决定。
- 若课程指导书规定必须使用特定排序、队列结构或输出格式，以附件复核结论更新本设计。

## 10. 变更记录

| 版本   | 日期       | 变更内容                                                                                               |
| ------ | ---------- | ------------------------------------------------------------------------------------------------------ |
| v0.1.0 | 2026-09-03 | 建立模块边界、核心结构体、公共函数及关键设计决策草案                                                   |
| v0.2.0 | 2026-09-24 | 公共接口落盘；完成图管理、DFS/BFS、Dijkstra、Floyd、路径还原、文本存储和控制台原型；记录人工测试图结果 |
