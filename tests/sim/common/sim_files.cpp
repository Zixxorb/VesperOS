// The board's files, as a folder on the PC. The firmware's paths start at "/", and some of its menus
// delete things, so every file call it can make is sent here (build.py: the linker's --wrap, and a
// build that finds any other file, network or process call in the firmware's objects stops): the
// path is taken inside the folder, and one with ".." in it is refused.
#include "sim.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <unistd.h>
#include "rtthread.h"

// the C library's own (this file's calls would come back here too: the linker wraps them everywhere)
extern "C" {
int __real_open64(const char*, int, ...);
int __real_stat64(const char*, struct stat64*);
DIR* __real_opendir(const char*);
struct dirent64* __real_readdir64(DIR*);
int __real_mkdir(const char*, mode_t);
int __real_unlink(const char*);
int __real_rmdir(const char*);
int __real_rename(const char*, const char*);
}

static char s_root[PATH_MAX];  // "": no files at all

void simFilesRoot(const char* dir) {
  struct stat64 st;
  if (!realpath(dir, s_root) || __real_stat64(s_root, &st) != 0 || !S_ISDIR(st.st_mode) || strcmp(s_root, "/") == 0) {
    fprintf(stderr, "sim: not a folder for the board's files: %s\n", dir);
    exit(2);
  }
  // the marker sim.py puts in a folder it made: any other folder (someone's own files) is refused
  char mark[PATH_MAX + 16];
  snprintf(mark, sizeof(mark), "%s/.vesper-sim", s_root);
  if (__real_stat64(mark, &st) != 0) {
    fprintf(stderr, "sim: %s wasn't made by the simulator (no .vesper-sim in it): not used\n", s_root);
    exit(2);
  }
}

struct Inside {  // a firmware path, inside the folder; p is null when refused
  char buf[PATH_MAX];
  const char* p = nullptr;
  explicit Inside(const char* path) {
    if (!s_root[0] || !path || path[0] != '/') { errno = EACCES; return; }
    if (strncmp(path, "/littlefs", 9) == 0 && (path[9] == '/' || !path[9])) path += 9;  // (the ESP32's mount point)
    for (const char* q = path; (q = strstr(q, "..")) != nullptr; q += 2)
      if ((q == path || q[-1] == '/') && (q[2] == '/' || !q[2])) { errno = EACCES; return; }
    if (strcmp(path, "/.vesper-sim") == 0) { errno = ENOENT; return; }
    int n = snprintf(buf, sizeof(buf), "%s%s%s", s_root, *path == '/' ? "" : "/", path);
    if (n < 0 || n >= (int)sizeof(buf)) { errno = ENAMETOOLONG; return; }
    p = buf;
  }
};

extern "C" {
int __wrap_open64(const char* path, int flags, ...) { Inside i(path); return i.p ? __real_open64(i.p, flags | O_NOFOLLOW, 0644) : -1; }
int __wrap_stat64(const char* path, struct stat64* st) { Inside i(path); return i.p ? __real_stat64(i.p, st) : -1; }
DIR* __wrap_opendir(const char* path) { Inside i(path); return i.p ? __real_opendir(i.p) : nullptr; }
struct dirent64* __wrap_readdir64(DIR* d) {
  struct dirent64* e;
  while ((e = __real_readdir64(d)) && strcmp(e->d_name, ".vesper-sim") == 0) {}
  return e;
}
int __wrap_mkdir(const char* path, mode_t) { Inside i(path); return i.p ? __real_mkdir(i.p, 0755) : -1; }
int __wrap_unlink(const char* path) { Inside i(path); return i.p ? __real_unlink(i.p) : -1; }
int __wrap_rmdir(const char* path) { Inside i(path); return i.p ? __real_rmdir(i.p) : -1; }
int __wrap_rename(const char* a, const char* b) { Inside i(a), j(b); return i.p && j.p ? __real_rename(i.p, j.p) : -1; }
// the T-Deck's data partition: 4 MB with a third in use, whatever the PC's disk is
int __wrap_statfs64(const char*, struct statfs64* s) {
  memset(s, 0, sizeof(*s));
  s->f_bsize = 4096;
  s->f_blocks = 1024;
  s->f_bfree = s->f_bavail = 690;
  return 0;
}
}

int dfs_mount(const char*, const char*, const char*, unsigned long, const void*) { return s_root[0] ? 0 : -1; }
int dfs_unmount(const char*) { return 0; }
int dfs_mkfs(const char*, const char*) { simExit("format: the board would erase all its files"); }
