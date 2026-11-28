// The microSD card on the SF32 (see SF32SDCard.h). The SDK's SPI SD driver (spi_msd.c, on
// SPI1 with the radio, CS PA43) probes the card at boot as block device "sd0"; this mounts it
// with ELM FatFs (FAT, exFAT) at /sd on top of the internal littlefs ("/"). Only the companion
// build has the driver and FatFs (project_companion/proj.conf): elsewhere these say "no card".
#include "SF32SDCard.h"
#include <rtthread.h>
#include <string.h>
#include <stdio.h>

#if defined(RT_USING_DFS_ELMFAT) && defined(RT_USING_SPI_MSD)
#include <dfs_fs.h>
#include <dfs_posix.h>
#define LOG_TAG "sd"
#include <ulog.h>

#define SD_DEV   "sd0"
#define SD_ROOT  "/sd"
#define SD_PATH_MAX 96

extern "C" int rt_spi_msd_init(void);  // the SDK's probe (spi_msd.c), also run at boot

namespace sdcard {

static bool s_mounted = false;

static const char* full(const char* path, char* buf) {
  snprintf(buf, SD_PATH_MAX, SD_ROOT "%s", path);
  return buf;
}

bool mount() {
  if (s_mounted) return true;
  if (!rt_device_find(SD_DEV)) {
    // no card at boot: probe again (a card put in since). It takes a moment with no card:
    // the caller asks rarely (start-up, the SD card page, Retry)
    rt_spi_msd_init();
    if (!rt_device_find(SD_DEV)) return false;
  }
  ::mkdir(SD_ROOT, 0);  // the mount point on littlefs (fine if it's there)
  if (dfs_mount(SD_DEV, SD_ROOT, "elm", 0, 0) != 0) {
    LOG_W("card found but not mounted (not FAT/exFAT?), errno %d", rt_get_errno());
    return false;
  }
  s_mounted = true;
  LOG_I("card mounted at " SD_ROOT);
  return true;
}

bool mounted() { return s_mounted; }

void unmount() {
  if (!s_mounted) return;
  dfs_unmount(SD_ROOT);
  s_mounted = false;
}

bool info(uint32_t* total_mb, uint32_t* free_mb, const char** type) {
  if (!s_mounted) return false;
  struct statfs s;
  if (statfs(SD_ROOT, &s) != 0) return false;
  uint64_t bs = s.f_bsize;
  if (total_mb) *total_mb = (uint32_t)((bs * s.f_blocks) >> 20);
  if (free_mb) *free_mb = (uint32_t)((bs * s.f_bfree) >> 20);
  if (type) *type = "FAT";
  return true;
}

static bool put(const char* path, const void* data, size_t n, int flags) {
  if (!s_mounted) return false;
  char p[SD_PATH_MAX];
  int fd = open(full(path, p), O_WRONLY | O_CREAT | flags, 0);
  if (fd < 0) return false;
  bool ok = n == 0 || ::write(fd, data, n) == (int)n;
  fsync(fd);
  close(fd);
  return ok;
}

bool append(const char* path, const void* data, size_t n) { return put(path, data, n, O_APPEND); }
bool write(const char* path, const void* data, size_t n) { return put(path, data, n, O_TRUNC); }

long size(const char* path) {
  if (!s_mounted) return -1;
  char p[SD_PATH_MAX];
  struct stat st;
  return stat(full(path, p), &st) == 0 ? (long)st.st_size : -1;
}

bool mkdir(const char* path) {
  if (!s_mounted) return false;
  char p[SD_PATH_MAX];
  struct stat st;
  if (stat(full(path, p), &st) == 0) return true;
  return ::mkdir(p, 0) == 0;
}

bool remove(const char* path) {
  if (!s_mounted) return false;
  char p[SD_PATH_MAX];
  return unlink(full(path, p)) == 0;
}

bool removeDir(const char* path) {
  if (!s_mounted) return false;
  char p[SD_PATH_MAX], f[SD_PATH_MAX + 20];
  full(path, p);
  if (DIR* d = opendir(p)) {
    while (struct dirent* e = readdir(d)) {
      if (e->d_name[0] == '.') continue;
      snprintf(f, sizeof(f), "%s/%s", p, e->d_name);
      unlink(f);
    }
    closedir(d);
  }
  return unlink(p) == 0;
}

bool rename(const char* from, const char* to) {
  if (!s_mounted) return false;
  char a[SD_PATH_MAX], b[SD_PATH_MAX];
  return ::rename(full(from, a), full(to, b)) == 0;
}

int listDirs(const char* path, char (*names)[16], int max) {
  if (!s_mounted) return 0;
  char p[SD_PATH_MAX];
  int n = 0;
  if (DIR* d = opendir(full(path, p))) {
    while (struct dirent* e = readdir(d)) {
      if (n >= max) break;
      if (e->d_name[0] == '.' || e->d_type != DT_DIR || strlen(e->d_name) > 15) continue;
      strcpy(names[n++], e->d_name);
    }
    closedir(d);
  }
  return n;
}

}  // namespace sdcard

#else  // no SD support in this firmware (repeater, room server)

namespace sdcard {
bool mount() { return false; }
bool mounted() { return false; }
void unmount() {}
bool info(uint32_t*, uint32_t*, const char**) { return false; }
bool append(const char*, const void*, size_t) { return false; }
bool write(const char*, const void*, size_t) { return false; }
long size(const char*) { return -1; }
bool mkdir(const char*) { return false; }
bool remove(const char*) { return false; }
bool removeDir(const char*) { return false; }
bool rename(const char*, const char*) { return false; }
int listDirs(const char*, char (*)[16], int) { return 0; }
}  // namespace sdcard

#endif
