#pragma once
#include "campus.h"
#include <stdio.h>
#include <wchar.h>

/* 内部文件工具。返回的路径由调用方 free；不对地图模块增加业务功能。 */
wchar_t *campusWidePath(const char *path); /* UTF-8 路径转为 Windows 文件接口需要的宽字符串。 */
char *campusDefaultMapPath(void);
typedef bool (*CampusFileWriter)(FILE *fp, void *context);
bool campusAtomicWrite(const char *path, CampusFileWriter writer, void *context);
