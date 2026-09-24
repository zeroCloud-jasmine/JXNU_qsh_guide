#include "../include/storage.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#endif

namespace {

const int MAX_LINE_LENGTH = 2048;
const int MAX_PATH_LENGTH = 512;

void clear_error(StorageError* error) {
    if (error == 0) {
        return;
    }
    error->status = STORAGE_OK;
    error->line_number = 0;
    error->message[0] = '\0';
}

void set_error(StorageError* error, StorageStatus status, int line_number,
               const char* message) {
    if (error == 0) {
        return;
    }
    error->status = status;
    error->line_number = line_number;
    if (message == 0) {
        error->message[0] = '\0';
        return;
    }
#ifdef _MSC_VER
    strncpy_s(error->message, MAX_ERROR_MESSAGE_LENGTH, message, _TRUNCATE);
#else
    std::strncpy(error->message, message, MAX_ERROR_MESSAGE_LENGTH - 1);
    error->message[MAX_ERROR_MESSAGE_LENGTH - 1] = '\0';
#endif
}

FILE* open_file(const char* path, const char* mode) {
#ifdef _MSC_VER
    FILE* file = 0;
    if (fopen_s(&file, path, mode) != 0) {
        return 0;
    }
    return file;
#else
    return std::fopen(path, mode);
#endif
}

int file_exists(const char* path) {
    struct stat info;
    if (path == 0 || stat(path, &info) != 0) {
        return 0;
    }
#ifdef _WIN32
    return (info.st_mode & _S_IFREG) != 0;
#else
    return (info.st_mode & S_IFREG) != 0;
#endif
}

int make_directory(const char* path) {
    if (path == 0 || path[0] == '\0') {
        return 0;
    }
#ifdef _WIN32
    const int result = _mkdir(path);
#else
    const int result = mkdir(path, 0755);
#endif
    return result == 0 || errno == EEXIST;
}

int join_path(const char* directory, const char* filename,
              char output[], int capacity) {
    if (directory == 0 || filename == 0 || output == 0 || capacity <= 0) {
        return 0;
    }
    const int directory_length = static_cast<int>(std::strlen(directory));
    const int filename_length = static_cast<int>(std::strlen(filename));
    const int needs_separator = directory_length > 0 &&
        directory[directory_length - 1] != '/' &&
        directory[directory_length - 1] != '\\';
    if (directory_length + needs_separator + filename_length + 1 > capacity) {
        return 0;
    }
    std::memcpy(output, directory, directory_length);
    int position = directory_length;
    if (needs_separator) {
        output[position++] = '/';
    }
    std::memcpy(output + position, filename, filename_length + 1);
    return 1;
}

void trim_text(char* text) {
    if (text == 0) {
        return;
    }
    int start = 0;
    while (text[start] == ' ' || text[start] == '\t') {
        ++start;
    }
    int length = static_cast<int>(std::strlen(text + start));
    while (length > 0 &&
           (text[start + length - 1] == ' ' ||
            text[start + length - 1] == '\t' ||
            text[start + length - 1] == '\r' ||
            text[start + length - 1] == '\n')) {
        --length;
    }
    if (start > 0 && length > 0) {
        std::memmove(text, text + start, length);
    }
    text[length] = '\0';
}

void remove_utf8_bom(char* text) {
    if (text == 0 || std::strlen(text) < 3) {
        return;
    }
    const unsigned char* bytes = reinterpret_cast<unsigned char*>(text);
    if (bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
        std::memmove(text, text + 3, std::strlen(text + 3) + 1);
    }
}

int split_fields(char* line, char* fields[], int expected_count) {
    int count = 0;
    char* current = line;
    while (count < expected_count) {
        fields[count++] = current;
        char* separator = std::strchr(current, '|');
        if (separator == 0) {
            break;
        }
        *separator = '\0';
        current = separator + 1;
    }
    if (count != expected_count || std::strchr(current, '|') != 0) {
        return 0;
    }
    for (int i = 0; i < count; ++i) {
        trim_text(fields[i]);
    }
    return 1;
}

int parse_integer(const char* text, int minimum, int maximum, int* value) {
    if (text == 0 || value == 0 || text[0] == '\0') {
        return 0;
    }
    char* end = 0;
    errno = 0;
    const long parsed = std::strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        parsed < minimum || parsed > maximum) {
        return 0;
    }
    *value = static_cast<int>(parsed);
    return 1;
}

int copy_text(char destination[], int capacity, const char* source) {
    if (destination == 0 || source == 0 || capacity <= 0) {
        return 0;
    }
    const int length = static_cast<int>(std::strlen(source));
    if (length == 0 || length >= capacity) {
        return 0;
    }
    std::memcpy(destination, source, length + 1);
    return 1;
}

int is_ignored_line(const char* line) {
    return line[0] == '\0' || line[0] == '#';
}

StorageStatus read_spots(const char* path, WeightedGraph* graph,
                         StorageError* error) {
    FILE* file = open_file(path, "rb");
    if (file == 0) {
        set_error(error, file_exists(path) ? STORAGE_OPEN_FAILED
                                           : STORAGE_FILE_NOT_FOUND,
                  0, "无法打开景点数据文件");
        return error == 0 ? STORAGE_OPEN_FAILED : error->status;
    }

    char line[MAX_LINE_LENGTH];
    int line_number = 0;
    while (std::fgets(line, sizeof(line), file) != 0) {
        ++line_number;
        if (line_number == 1) {
            remove_utf8_bom(line);
        }
        if (std::strchr(line, '\n') == 0 && !std::feof(file)) {
            std::fclose(file);
            set_error(error, STORAGE_FORMAT_ERROR, line_number,
                      "景点记录过长");
            return STORAGE_FORMAT_ERROR;
        }
        trim_text(line);
        if (is_ignored_line(line)) {
            continue;
        }

        char* fields[8];
        if (!split_fields(line, fields, 8)) {
            std::fclose(file);
            set_error(error, STORAGE_FORMAT_ERROR, line_number,
                      "景点记录必须包含 8 个字段");
            return STORAGE_FORMAT_ERROR;
        }

        ScenicSpot spot;
        std::memset(&spot, 0, sizeof(spot));
        if (!parse_integer(fields[0], 1, 9999, &spot.id) ||
            !copy_text(spot.name, MAX_NAME_LENGTH, fields[1]) ||
            !copy_text(spot.category, MAX_CATEGORY_LENGTH, fields[2]) ||
            !copy_text(spot.district, MAX_DISTRICT_LENGTH, fields[3]) ||
            !copy_text(spot.description, MAX_DESCRIPTION_LENGTH, fields[4]) ||
            !copy_text(spot.image_path, MAX_IMAGE_PATH_LENGTH, fields[5]) ||
            !parse_integer(fields[6], 0, 10000, &spot.map_x) ||
            !parse_integer(fields[7], 0, 10000, &spot.map_y)) {
            std::fclose(file);
            set_error(error, STORAGE_FORMAT_ERROR, line_number,
                      "景点字段类型、长度或范围无效");
            return STORAGE_FORMAT_ERROR;
        }
        spot.is_active = 1;
        const GraphStatus graph_status = add_spot(graph, &spot);
        if (graph_status != GRAPH_OK) {
            std::fclose(file);
            set_error(error, STORAGE_VALIDATION_ERROR, line_number,
                      graph_status_message(graph_status));
            return STORAGE_VALIDATION_ERROR;
        }
    }
    if (std::ferror(file)) {
        std::fclose(file);
        set_error(error, STORAGE_READ_FAILED, line_number,
                  "读取景点数据时发生错误");
        return STORAGE_READ_FAILED;
    }
    std::fclose(file);
    return STORAGE_OK;
}

StorageStatus read_roads(const char* path, WeightedGraph* graph,
                         StorageError* error) {
    FILE* file = open_file(path, "rb");
    if (file == 0) {
        set_error(error, file_exists(path) ? STORAGE_OPEN_FAILED
                                           : STORAGE_FILE_NOT_FOUND,
                  0, "无法打开道路数据文件");
        return error == 0 ? STORAGE_OPEN_FAILED : error->status;
    }

    char line[MAX_LINE_LENGTH];
    int line_number = 0;
    while (std::fgets(line, sizeof(line), file) != 0) {
        ++line_number;
        if (line_number == 1) {
            remove_utf8_bom(line);
        }
        if (std::strchr(line, '\n') == 0 && !std::feof(file)) {
            std::fclose(file);
            set_error(error, STORAGE_FORMAT_ERROR, line_number,
                      "道路记录过长");
            return STORAGE_FORMAT_ERROR;
        }
        trim_text(line);
        if (is_ignored_line(line)) {
            continue;
        }

        char* fields[4];
        if (!split_fields(line, fields, 4)) {
            std::fclose(file);
            set_error(error, STORAGE_FORMAT_ERROR, line_number,
                      "道路记录必须包含 4 个字段");
            return STORAGE_FORMAT_ERROR;
        }
        Road road;
        if (!parse_integer(fields[0], 1, 9999, &road.from_id) ||
            !parse_integer(fields[1], 1, 9999, &road.to_id) ||
            !parse_integer(fields[2], 1, 1000000, &road.distance_m) ||
            !parse_integer(fields[3], 1, 10000, &road.time_min)) {
            std::fclose(file);
            set_error(error, STORAGE_FORMAT_ERROR, line_number,
                      "道路字段类型或范围无效");
            return STORAGE_FORMAT_ERROR;
        }
        const GraphStatus graph_status = add_road(graph, &road);
        if (graph_status != GRAPH_OK) {
            std::fclose(file);
            set_error(error, STORAGE_VALIDATION_ERROR, line_number,
                      graph_status_message(graph_status));
            return STORAGE_VALIDATION_ERROR;
        }
    }
    if (std::ferror(file)) {
        std::fclose(file);
        set_error(error, STORAGE_READ_FAILED, line_number,
                  "读取道路数据时发生错误");
        return STORAGE_READ_FAILED;
    }
    std::fclose(file);
    return STORAGE_OK;
}

StorageStatus write_spots(const char* path, const WeightedGraph* graph,
                          StorageError* error) {
    FILE* file = open_file(path, "wb");
    if (file == 0) {
        set_error(error, STORAGE_OPEN_FAILED, 0, "无法创建景点数据文件");
        return STORAGE_OPEN_FAILED;
    }
    int ids[MAX_SPOTS];
    const int count = collect_all_spots(graph, ids, MAX_SPOTS);
    if (count < 0) {
        std::fclose(file);
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "无法收集景点数据");
        return STORAGE_VALIDATION_ERROR;
    }
    for (int i = 0; i < count; ++i) {
        const ScenicSpot* spot = get_spot_by_id(graph, ids[i]);
        if (spot == 0 || std::fprintf(
                file, "%d|%s|%s|%s|%s|%s|%d|%d\n", spot->id, spot->name,
                spot->category, spot->district, spot->description,
                spot->image_path, spot->map_x, spot->map_y) < 0) {
            std::fclose(file);
            set_error(error, STORAGE_WRITE_FAILED, i + 1,
                      "写入景点数据失败");
            return STORAGE_WRITE_FAILED;
        }
    }
    if (std::fclose(file) != 0) {
        set_error(error, STORAGE_WRITE_FAILED, 0, "关闭景点文件失败");
        return STORAGE_WRITE_FAILED;
    }
    return STORAGE_OK;
}

StorageStatus write_roads(const char* path, const WeightedGraph* graph,
                          StorageError* error) {
    FILE* file = open_file(path, "wb");
    if (file == 0) {
        set_error(error, STORAGE_OPEN_FAILED, 0, "无法创建道路数据文件");
        return STORAGE_OPEN_FAILED;
    }
    Road roads[MAX_SPOTS * (MAX_SPOTS - 1) / 2];
    const int count = collect_all_roads(
        graph, roads, MAX_SPOTS * (MAX_SPOTS - 1) / 2);
    if (count < 0) {
        std::fclose(file);
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "无法收集道路数据");
        return STORAGE_VALIDATION_ERROR;
    }
    for (int i = 0; i < count; ++i) {
        if (std::fprintf(file, "%d|%d|%d|%d\n", roads[i].from_id,
                         roads[i].to_id, roads[i].distance_m,
                         roads[i].time_min) < 0) {
            std::fclose(file);
            set_error(error, STORAGE_WRITE_FAILED, i + 1,
                      "写入道路数据失败");
            return STORAGE_WRITE_FAILED;
        }
    }
    if (std::fclose(file) != 0) {
        set_error(error, STORAGE_WRITE_FAILED, 0, "关闭道路文件失败");
        return STORAGE_WRITE_FAILED;
    }
    return STORAGE_OK;
}

StorageStatus replace_file(const char* temporary_path, const char* final_path,
                           StorageError* error) {
    std::remove(final_path);
    if (std::rename(temporary_path, final_path) != 0) {
        set_error(error, STORAGE_WRITE_FAILED, 0, "替换运行数据文件失败");
        return STORAGE_WRITE_FAILED;
    }
    return STORAGE_OK;
}

}  // namespace

StorageStatus load_graph_files(const char* spots_path, const char* roads_path,
                               WeightedGraph* graph, StorageError* error) {
    if (spots_path == 0 || roads_path == 0 || graph == 0) {
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "加载参数无效");
        return STORAGE_VALIDATION_ERROR;
    }
    clear_error(error);
    WeightedGraph candidate;
    init_graph(&candidate);

    StorageStatus status = read_spots(spots_path, &candidate, error);
    if (status != STORAGE_OK) {
        return status;
    }
    status = read_roads(roads_path, &candidate, error);
    if (status != STORAGE_OK) {
        return status;
    }
    *graph = candidate;
    clear_error(error);
    return STORAGE_OK;
}

StorageStatus load_startup_graph(const char* runtime_directory,
                                 const char* default_directory,
                                 WeightedGraph* graph,
                                 int* used_default_data,
                                 StorageError* error) {
    if (runtime_directory == 0 || default_directory == 0 || graph == 0) {
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "启动加载参数无效");
        return STORAGE_VALIDATION_ERROR;
    }
    if (used_default_data != 0) {
        *used_default_data = 0;
    }

    char runtime_spots[MAX_PATH_LENGTH];
    char runtime_roads[MAX_PATH_LENGTH];
    char default_spots[MAX_PATH_LENGTH];
    char default_roads[MAX_PATH_LENGTH];
    if (!join_path(runtime_directory, "spots.txt", runtime_spots,
                   MAX_PATH_LENGTH) ||
        !join_path(runtime_directory, "roads.txt", runtime_roads,
                   MAX_PATH_LENGTH) ||
        !join_path(default_directory, "spots.txt", default_spots,
                   MAX_PATH_LENGTH) ||
        !join_path(default_directory, "roads.txt", default_roads,
                   MAX_PATH_LENGTH)) {
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "数据路径过长");
        init_graph(graph);
        return STORAGE_VALIDATION_ERROR;
    }

    if (file_exists(runtime_spots) && file_exists(runtime_roads)) {
        const StorageStatus runtime_status = load_graph_files(
            runtime_spots, runtime_roads, graph, error);
        if (runtime_status == STORAGE_OK) {
            return STORAGE_OK;
        }
    }

    const StorageStatus default_status = load_graph_files(
        default_spots, default_roads, graph, error);
    if (default_status == STORAGE_OK) {
        if (used_default_data != 0) {
            *used_default_data = 1;
        }
        return STORAGE_OK;
    }

    init_graph(graph);
    return default_status;
}

StorageStatus save_graph_files(const char* runtime_directory,
                               const WeightedGraph* graph,
                               StorageError* error) {
    if (runtime_directory == 0 || graph == 0) {
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "保存参数无效");
        return STORAGE_VALIDATION_ERROR;
    }
    clear_error(error);
    if (!make_directory(runtime_directory)) {
        set_error(error, STORAGE_OPEN_FAILED, 0, "无法创建运行数据目录");
        return STORAGE_OPEN_FAILED;
    }

    char spots_path[MAX_PATH_LENGTH];
    char roads_path[MAX_PATH_LENGTH];
    char spots_temporary[MAX_PATH_LENGTH];
    char roads_temporary[MAX_PATH_LENGTH];
    if (!join_path(runtime_directory, "spots.txt", spots_path,
                   MAX_PATH_LENGTH) ||
        !join_path(runtime_directory, "roads.txt", roads_path,
                   MAX_PATH_LENGTH) ||
        !join_path(runtime_directory, "spots.txt.tmp", spots_temporary,
                   MAX_PATH_LENGTH) ||
        !join_path(runtime_directory, "roads.txt.tmp", roads_temporary,
                   MAX_PATH_LENGTH)) {
        set_error(error, STORAGE_VALIDATION_ERROR, 0, "数据路径过长");
        return STORAGE_VALIDATION_ERROR;
    }

    StorageStatus status = write_spots(spots_temporary, graph, error);
    if (status != STORAGE_OK) {
        return status;
    }
    status = write_roads(roads_temporary, graph, error);
    if (status != STORAGE_OK) {
        std::remove(spots_temporary);
        return status;
    }
    status = replace_file(spots_temporary, spots_path, error);
    if (status != STORAGE_OK) {
        std::remove(roads_temporary);
        return status;
    }
    status = replace_file(roads_temporary, roads_path, error);
    if (status != STORAGE_OK) {
        return status;
    }
    clear_error(error);
    return STORAGE_OK;
}

const char* storage_status_message(StorageStatus status) {
    switch (status) {
        case STORAGE_OK: return "操作成功";
        case STORAGE_FILE_NOT_FOUND: return "数据文件不存在";
        case STORAGE_OPEN_FAILED: return "无法打开数据文件";
        case STORAGE_READ_FAILED: return "读取数据失败";
        case STORAGE_WRITE_FAILED: return "写入数据失败";
        case STORAGE_FORMAT_ERROR: return "数据格式错误";
        case STORAGE_VALIDATION_ERROR: return "数据校验失败";
        default: return "未知存储错误";
    }
}
