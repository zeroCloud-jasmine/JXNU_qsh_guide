#ifndef NANCHANG_GUIDE_STORAGE_H
#define NANCHANG_GUIDE_STORAGE_H

#include "graph.h"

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
const char* storage_status_message(StorageStatus status);

#endif
