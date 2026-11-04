#pragma once
#include <stdbool.h>
#include <stdio.h>

/* 内部文件工具。返回的路径由调用方 free；不对地图模块增加业务功能。 */
FILE *campusOpenRead(const char *path); /* 只读打开文件，支持 UTF-8 中文路径。 */
bool campusFileExists(const char *path);
char *campusDefaultMapPath(void);
/* writer 是写文件的函数；context 是交给它的数据，地图和分类共用安全保存流程。 */
typedef bool (*CampusFileWriter)(FILE *fp, void *context);
bool campusAtomicWrite(const char *path, CampusFileWriter writer, void *context);
