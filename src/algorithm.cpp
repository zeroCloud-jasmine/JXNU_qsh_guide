#include "../include/algorithm.h"

#include <cstring>

namespace {

int valid_mode(WeightMode mode) {
    return mode == WEIGHT_DISTANCE || mode == WEIGHT_TIME ||
           mode == WEIGHT_HOPS;
}

int edge_weight(const WeightedGraph* graph, int from_index, int to_index,
                WeightMode mode) {
    if (graph == 0 || from_index < 0 || from_index >= MAX_SPOTS ||
        to_index < 0 || to_index >= MAX_SPOTS ||
        !graph->spots[from_index].is_active ||
        !graph->spots[to_index].is_active || from_index == to_index ||
        graph->distance[from_index][to_index] >= INF ||
        graph->travel_time[from_index][to_index] >= INF) {
        return INF;
    }
    if (mode == WEIGHT_DISTANCE) {
        return graph->distance[from_index][to_index];
    }
    if (mode == WEIGHT_TIME) {
        return graph->travel_time[from_index][to_index];
    }
    return 1;
}

int collect_active_indices(const WeightedGraph* graph, int indices[]) {
    int count = 0;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        if (graph->spots[i].is_active) {
            indices[count++] = i;
        }
    }
    for (int i = 1; i < count; ++i) {
        const int value = indices[i];
        int position = i - 1;
        while (position >= 0 &&
               graph->spots[indices[position]].id > graph->spots[value].id) {
            indices[position + 1] = indices[position];
            --position;
        }
        indices[position + 1] = value;
    }
    return count;
}

void reset_traversal(TraversalResult* result) {
    std::memset(result, 0, sizeof(TraversalResult));
    for (int i = 0; i < MAX_SPOTS; ++i) {
        result->spot_ids[i] = -1;
        result->component_start[i] = -1;
    }
}

void reset_path(PathResult* path) {
    std::memset(path, 0, sizeof(PathResult));
    path->primary_cost = INF;
    path->total_distance_m = INF;
    path->total_time_min = INF;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        path->spot_ids[i] = -1;
    }
}

void dfs_visit(const WeightedGraph* graph, int index, int visited[],
               const int ordered_indices[], int active_count,
               TraversalResult* result) {
    visited[index] = 1;
    result->spot_ids[result->count++] = graph->spots[index].id;
    for (int position = 0; position < active_count; ++position) {
        const int neighbor = ordered_indices[position];
        if (!visited[neighbor] &&
            edge_weight(graph, index, neighbor, WEIGHT_DISTANCE) < INF) {
            dfs_visit(graph, neighbor, visited, ordered_indices, active_count,
                      result);
        }
    }
}

GraphStatus append_bfs_component(const WeightedGraph* graph, int start_index,
                                 int visited[], const int ordered_indices[],
                                 int active_count, TraversalResult* result) {
    int queue[MAX_SPOTS];
    int front = 0;
    int back = 0;
    queue[back++] = start_index;
    visited[start_index] = 1;

    while (front < back) {
        const int current = queue[front++];
        if (result->count >= MAX_SPOTS) {
            return GRAPH_BUFFER_TOO_SMALL;
        }
        result->spot_ids[result->count++] = graph->spots[current].id;
        for (int position = 0; position < active_count; ++position) {
            const int neighbor = ordered_indices[position];
            if (!visited[neighbor] &&
                edge_weight(graph, current, neighbor, WEIGHT_DISTANCE) < INF) {
                visited[neighbor] = 1;
                queue[back++] = neighbor;
            }
        }
    }
    return GRAPH_OK;
}

}  // namespace

GraphStatus depth_first_traversal(const WeightedGraph* graph, int start_id,
                                  TraversalResult* result) {
    if (graph == 0 || result == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    reset_traversal(result);
    const int start_index = find_spot_index_by_id(graph, start_id);
    if (start_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }

    int ordered_indices[MAX_SPOTS];
    const int active_count = collect_active_indices(graph, ordered_indices);
    int visited[MAX_SPOTS] = {0};

    result->component_start[result->component_count++] = result->count;
    dfs_visit(graph, start_index, visited, ordered_indices, active_count, result);
    for (int position = 0; position < active_count; ++position) {
        const int index = ordered_indices[position];
        if (!visited[index]) {
            result->component_start[result->component_count++] = result->count;
            dfs_visit(graph, index, visited, ordered_indices, active_count,
                      result);
        }
    }
    return GRAPH_OK;
}

GraphStatus breadth_first_traversal(const WeightedGraph* graph, int start_id,
                                    TraversalResult* result) {
    if (graph == 0 || result == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    reset_traversal(result);
    const int start_index = find_spot_index_by_id(graph, start_id);
    if (start_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }

    int ordered_indices[MAX_SPOTS];
    const int active_count = collect_active_indices(graph, ordered_indices);
    int visited[MAX_SPOTS] = {0};

    result->component_start[result->component_count++] = result->count;
    GraphStatus status = append_bfs_component(
        graph, start_index, visited, ordered_indices, active_count, result);
    if (status != GRAPH_OK) {
        return status;
    }
    for (int position = 0; position < active_count; ++position) {
        const int index = ordered_indices[position];
        if (!visited[index]) {
            result->component_start[result->component_count++] = result->count;
            status = append_bfs_component(
                graph, index, visited, ordered_indices, active_count, result);
            if (status != GRAPH_OK) {
                return status;
            }
        }
    }
    return GRAPH_OK;
}

GraphStatus dijkstra(const WeightedGraph* graph, int start_id,
                     WeightMode mode, DijkstraResult* result) {
    if (graph == 0 || result == 0 || !valid_mode(mode)) {
        return GRAPH_INVALID_ARGUMENT;
    }
    const int start_index = find_spot_index_by_id(graph, start_id);
    if (start_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }

    result->start_index = start_index;
    result->mode = mode;
    int visited[MAX_SPOTS] = {0};
    for (int i = 0; i < MAX_SPOTS; ++i) {
        result->cost[i] = INF;
        result->predecessor[i] = -1;
    }
    result->cost[start_index] = 0;

    int ordered_indices[MAX_SPOTS];
    const int active_count = collect_active_indices(graph, ordered_indices);
    for (int iteration = 0; iteration < active_count; ++iteration) {
        int current = -1;
        for (int position = 0; position < active_count; ++position) {
            const int candidate = ordered_indices[position];
            if (visited[candidate]) {
                continue;
            }
            if (current < 0 || result->cost[candidate] < result->cost[current] ||
                (result->cost[candidate] == result->cost[current] &&
                 graph->spots[candidate].id < graph->spots[current].id)) {
                current = candidate;
            }
        }
        if (current < 0 || result->cost[current] >= INF) {
            break;
        }
        visited[current] = 1;

        for (int position = 0; position < active_count; ++position) {
            const int neighbor = ordered_indices[position];
            if (visited[neighbor]) {
                continue;
            }
            const int weight = edge_weight(graph, current, neighbor, mode);
            if (weight >= INF || result->cost[current] >= INF ||
                result->cost[current] > INF - weight) {
                continue;
            }
            const int candidate_cost = result->cost[current] + weight;
            const int old_predecessor = result->predecessor[neighbor];
            if (candidate_cost < result->cost[neighbor] ||
                (candidate_cost == result->cost[neighbor] &&
                 (old_predecessor < 0 ||
                  graph->spots[current].id <
                      graph->spots[old_predecessor].id))) {
                result->cost[neighbor] = candidate_cost;
                result->predecessor[neighbor] = current;
            }
        }
    }
    return GRAPH_OK;
}

GraphStatus build_dijkstra_path(const WeightedGraph* graph,
                                const DijkstraResult* dijkstra_result,
                                int end_id, PathResult* path) {
    if (graph == 0 || dijkstra_result == 0 || path == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    reset_path(path);
    const int start_index = dijkstra_result->start_index;
    const int end_index = find_spot_index_by_id(graph, end_id);
    if (start_index < 0 || start_index >= MAX_SPOTS ||
        !graph->spots[start_index].is_active || end_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }
    if (dijkstra_result->cost[end_index] >= INF) {
        return GRAPH_UNREACHABLE;
    }

    int reverse_indices[MAX_SPOTS];
    int count = 0;
    int current = end_index;
    while (current >= 0 && count < MAX_SPOTS) {
        reverse_indices[count++] = current;
        if (current == start_index) {
            break;
        }
        current = dijkstra_result->predecessor[current];
    }
    if (count == 0 || reverse_indices[count - 1] != start_index) {
        reset_path(path);
        return GRAPH_DATA_ERROR;
    }

    path->count = count;
    for (int i = 0; i < count; ++i) {
        path->spot_ids[i] = graph->spots[reverse_indices[count - i - 1]].id;
    }
    path->primary_cost = dijkstra_result->cost[end_index];
    const GraphStatus totals_status = calculate_path_totals(graph, path);
    if (totals_status != GRAPH_OK) {
        reset_path(path);
        return totals_status;
    }
    return GRAPH_OK;
}

GraphStatus floyd(const WeightedGraph* graph, WeightMode mode,
                  FloydResult* result) {
    if (graph == 0 || result == 0 || !valid_mode(mode)) {
        return GRAPH_INVALID_ARGUMENT;
    }
    result->mode = mode;
    for (int i = 0; i < MAX_SPOTS; ++i) {
        for (int j = 0; j < MAX_SPOTS; ++j) {
            result->cost[i][j] = INF;
            result->next[i][j] = -1;
            if (!graph->spots[i].is_active || !graph->spots[j].is_active) {
                continue;
            }
            if (i == j) {
                result->cost[i][j] = 0;
                result->next[i][j] = i;
                continue;
            }
            const int weight = edge_weight(graph, i, j, mode);
            if (weight < INF) {
                result->cost[i][j] = weight;
                result->next[i][j] = j;
            }
        }
    }

    int ordered_indices[MAX_SPOTS];
    const int active_count = collect_active_indices(graph, ordered_indices);
    for (int k_position = 0; k_position < active_count; ++k_position) {
        const int k = ordered_indices[k_position];
        for (int i_position = 0; i_position < active_count; ++i_position) {
            const int i = ordered_indices[i_position];
            if (result->cost[i][k] >= INF) {
                continue;
            }
            for (int j_position = 0; j_position < active_count; ++j_position) {
                const int j = ordered_indices[j_position];
                if (result->cost[k][j] >= INF ||
                    result->cost[i][k] > INF - result->cost[k][j]) {
                    continue;
                }
                const int candidate = result->cost[i][k] + result->cost[k][j];
                const int candidate_next = result->next[i][k];
                const int current_next = result->next[i][j];
                if (candidate < result->cost[i][j] ||
                    (candidate == result->cost[i][j] &&
                     candidate_next >= 0 && candidate_next != i &&
                     (current_next < 0 ||
                      graph->spots[candidate_next].id <
                          graph->spots[current_next].id))) {
                    result->cost[i][j] = candidate;
                    result->next[i][j] = candidate_next;
                }
            }
        }
    }
    return GRAPH_OK;
}

GraphStatus build_floyd_path(const WeightedGraph* graph,
                             const FloydResult* floyd_result,
                             int start_id, int end_id, PathResult* path) {
    if (graph == 0 || floyd_result == 0 || path == 0) {
        return GRAPH_INVALID_ARGUMENT;
    }
    reset_path(path);
    const int start_index = find_spot_index_by_id(graph, start_id);
    const int end_index = find_spot_index_by_id(graph, end_id);
    if (start_index < 0 || end_index < 0) {
        return GRAPH_SPOT_NOT_FOUND;
    }
    if (floyd_result->cost[start_index][end_index] >= INF ||
        floyd_result->next[start_index][end_index] < 0) {
        return GRAPH_UNREACHABLE;
    }

    int current = start_index;
    path->spot_ids[path->count++] = graph->spots[current].id;
    while (current != end_index) {
        if (path->count >= MAX_SPOTS) {
            reset_path(path);
            return GRAPH_DATA_ERROR;
        }
        current = floyd_result->next[current][end_index];
        if (current < 0 || current >= MAX_SPOTS ||
            !graph->spots[current].is_active) {
            reset_path(path);
            return GRAPH_DATA_ERROR;
        }
        path->spot_ids[path->count++] = graph->spots[current].id;
    }
    path->primary_cost = floyd_result->cost[start_index][end_index];
    const GraphStatus totals_status = calculate_path_totals(graph, path);
    if (totals_status != GRAPH_OK) {
        reset_path(path);
        return totals_status;
    }
    return GRAPH_OK;
}

GraphStatus calculate_path_totals(const WeightedGraph* graph,
                                  PathResult* path) {
    if (graph == 0 || path == 0 || path->count < 1 ||
        path->count > MAX_SPOTS) {
        return GRAPH_INVALID_ARGUMENT;
    }
    int total_distance = 0;
    int total_time = 0;
    for (int i = 0; i + 1 < path->count; ++i) {
        const int from_index = find_spot_index_by_id(graph, path->spot_ids[i]);
        const int to_index = find_spot_index_by_id(graph, path->spot_ids[i + 1]);
        if (from_index < 0 || to_index < 0 ||
            graph->distance[from_index][to_index] >= INF ||
            graph->travel_time[from_index][to_index] >= INF) {
            return GRAPH_DATA_ERROR;
        }
        if (total_distance > INF - graph->distance[from_index][to_index] ||
            total_time > INF - graph->travel_time[from_index][to_index]) {
            return GRAPH_DATA_ERROR;
        }
        total_distance += graph->distance[from_index][to_index];
        total_time += graph->travel_time[from_index][to_index];
    }
    path->total_distance_m = total_distance;
    path->total_time_min = total_time;
    return GRAPH_OK;
}

const char* weight_mode_name(WeightMode mode) {
    switch (mode) {
        case WEIGHT_DISTANCE: return "距离最短";
        case WEIGHT_TIME: return "时间最短";
        case WEIGHT_HOPS: return "道路段数最少";
        default: return "未知策略";
    }
}
