#define _CRT_SECURE_NO_WARNINGS
#include "campus_console.h"
#include "campus_gui.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

int main(int argc, char *argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    if (argc == 2 && strcmp(argv[1], "--console") == 0) {
        return runCampusConsole();
    }
    if (argc != 1) {
        printf("用法：CourseDesign.exe [--console]\n");
        return 2;
    }

    return runCampusGui();
}
