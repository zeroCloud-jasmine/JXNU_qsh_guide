#ifndef NANCHANG_GUIDE_INTERFACE_H
#define NANCHANG_GUIDE_INTERFACE_H

#include "algorithm.h"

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

#endif
