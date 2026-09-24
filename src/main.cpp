#include "../include/interface.h"
#include "../include/storage.h"

#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    WeightedGraph graph;
    init_graph(&graph);
    StorageError error;
    int used_default_data = 0;
    const StorageStatus status = load_startup_graph(
        "data/runtime", "data/default", &graph, &used_default_data, &error);

    if (status == STORAGE_OK) {
        std::printf("已加载%s数据：%d 个景点。\n",
                    used_default_data ? "默认" : "运行", graph.spot_count);
    } else {
        std::printf("数据加载失败，已进入空图安全状态：%s",
                    storage_status_message(status));
        if (error.line_number > 0) {
            std::printf("，第 %d 行", error.line_number);
        }
        if (error.message[0] != '\0') {
            std::printf("（%s）", error.message);
        }
        std::printf("。\n");
    }

    return run_console_interface(&graph);
}
