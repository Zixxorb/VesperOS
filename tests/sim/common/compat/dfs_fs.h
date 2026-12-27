// PC simulator: src/arduino/FS.cpp's "mount": the board's files are a folder (sim_files.cpp).
#pragma once
#include "rtthread.h"
#include <sys/statfs.h>
#define DFS_FD_MAX 16
int dfs_mount(const char* device, const char* path, const char* type, unsigned long flags, const void* data);
int dfs_unmount(const char* path);
int dfs_mkfs(const char* type, const char* device);
