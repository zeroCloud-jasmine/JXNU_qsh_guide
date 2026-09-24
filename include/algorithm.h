#ifndef NANCHANG_GUIDE_ALGORITHM_H
#define NANCHANG_GUIDE_ALGORITHM_H

#include "graph.h"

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
    WeightMode mode;
    int cost[MAX_SPOTS];
    int predecessor[MAX_SPOTS];
};

struct FloydResult {
    WeightMode mode;
    int cost[MAX_SPOTS][MAX_SPOTS];
    int next[MAX_SPOTS][MAX_SPOTS];
};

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
const char* weight_mode_name(WeightMode mode);

#endif
