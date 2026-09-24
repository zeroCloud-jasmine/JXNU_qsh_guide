# 南昌市景点模拟导航系统

#### 项目名称：

基于带权图的南昌市景点查询及模拟导航系统

#### 小组成员：

严怡凡，邱景皓，张小龙

#### 技术路线：

- 开发工具：Visual Studio Code
- 编译环境：MSVC x64
- 图形库：EasyX
- 开发语言：使用C++编译环境，核心代码采用C式面向过程写法
- 图存储结构：固定容量数组与邻接矩阵
- 主要数据结构：结构体、数组、二维数组、队列、图
- 主要算法：深度优先遍历（DFS）、广度优先遍历（BFS）、Dijkstra 单源最短路径算法和 Floyd 任意两点最短路径算法
- 数据存储：使用本地文本文件保存景点及道路信息
- 图形化功能：使用 EasyX 展示南昌景点地图、景点信息、道路及导航路线
- 项目管理：使用 Git 进行版本控制和多人协作

本项目将南昌市部分代表性景点抽象为图中的顶点，将景点之间的路线抽象为带权边，通过图的遍历和最短路径算法，实现景点信息查询、路线规划和图形化展示。

#### 目录说明

```
nanchang-guide/
├── README.md          项目介绍、环境配置和运行说明
├── .gitignore         Git忽略文件配置
├── assets/            图形界面使用的地图和景点图片
│   ├── map/           南昌景点分布示意图
│   └── spots/         景点展示图片
├── data/              景点和道路数据文件
│   ├── default/       项目默认数据
│   └── runtime/       程序运行过程中生成或修改的数据
├── docs/              需求、设计、测试和答辩相关文档
├── include/           各模块的头文件
├── src/               项目源代码
└── tests/             算法测试代码和测试数据
```

## 计划模块

项目后续计划划分为以下模块：

- `graph`：景点、道路和邻接矩阵管理
- `algorithm`：DFS、BFS、Dijkstra、Floyd 和路线还原
- `storage`：景点及道路数据的读取与保存
- `interface`：EasyX 图形界面、鼠标交互和路线显示
- `tests`：核心数据结构和算法测试

## 当前进度：

项目已完成第 4 周控制台原型：图管理、DFS、BFS、Dijkstra、Floyd、完整路线还原、三种导航策略、文本数据加载/保存和控制台菜单均已接通。EasyX 正式界面仍按计划在第 6～7 周实现。

- [需求规格说明书](docs/requirements.md)：唯一有效的需求基线，当前版本 v0.1.0，待小组确认
- [总体设计与公共接口草案](docs/design.md)：模块边界、数据结构和函数接口方向
- [第 1 周任务计划](docs/week-01-plan.md)：三人分工、交付物、风险和完成标准
- [第 4 周任务计划](docs/week-04-plan.md)：控制台原型、Floyd、持久化和测试安排
- [测试报告](docs/test-report.md)：本轮构建、自动测试和控制台演示结果

## 构建与运行

在仓库根目录打开已配置 MSVC x64 的 Developer PowerShell，执行：

```powershell
New-Item -ItemType Directory -Force build
cl /nologo /std:c++17 /EHsc /utf-8 /I include src\graph.cpp src\algorithm.cpp src\storage.cpp src\interface.cpp src\main.cpp /Fe:build\nanchang-guide-console.exe
.\build\nanchang-guide-console.exe
```

程序必须从仓库根目录启动，以便使用相对路径读取 `data/default/` 和 `data/runtime/`。

## 运行核心测试

```powershell
cl /nologo /std:c++17 /EHsc /utf-8 /I include src\graph.cpp src\algorithm.cpp src\storage.cpp tests\test_algorithm.cpp /Fe:build\test_algorithm.exe
.\build\test_algorithm.exe
```

测试不依赖 EasyX，覆盖图管理、删除景点清路、DFS/BFS、不连通图、Dijkstra、Floyd、三种权值策略、同点、不可达、正式数据规模及保存—加载往返一致性。

### Windows 中文编码

主程序和测试程序启动时都会自动把 Windows 控制台输入、输出代码页切换为 UTF-8。编译命令必须保留 `/utf-8`。如果仍看到中文乱码，请先确认已经重新编译，并执行本次生成的 `build\test_algorithm.exe`，不要继续运行修复前的旧文件。

## 数据文件

- `data/default/spots.txt`：默认景点数据，格式为 `id|name|category|district|description|image_path|map_x|map_y`。
- `data/default/roads.txt`：默认无向道路数据，格式为 `from_id|to_id|distance_m|time_min`。
- `data/runtime/`：程序保存的运行数据，不纳入版本控制；启动时整组优先加载，失败后回退到默认数据。

当前默认数据包含 12 个景点和 25 条教学用途的抽象道路。距离和时间只用于课程算法演示，不代表实时导航结果。
