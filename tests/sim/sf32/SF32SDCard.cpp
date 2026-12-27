// The microSD card is the real src/platform/SF32SDCard.cpp: its files are in /sd of the board's
// files (common/sim_files.cpp), as on the board, where the card appears there. Only the card itself
// is stood in for: whether it's in (sim_dev.sd: taken out, nothing on it can be reached), its size,
// and RT-Thread's unlink, which also removes an empty folder.
#include "SimDevices.h"
#include <rtthread.h>
#include <dfs_fs.h>
#include <dfs_posix.h>
#include <errno.h>
#include <string.h>

static rt_device_t cardFind(const char*) {
  static struct rt_device card;
  return sim_dev.sd ? &card : nullptr;
}
static bool cardIn() { if (!sim_dev.sd) errno = EIO; return sim_dev.sd; }
static int cardOpen(const char* path, int flags) { return cardIn() ? open(path, flags, 0) : -1; }
static int cardStat(const char* path, struct stat* st) { return cardIn() ? stat(path, st) : -1; }
static int cardUnlink(const char* path) { return !cardIn() ? -1 : unlink(path) == 0 ? 0 : rmdir(path); }
static DIR* cardDir(const char* path) { return cardIn() ? opendir(path) : nullptr; }
static int cardSpace(struct statfs* s) {
  if (!cardIn()) return -1;
  s->f_bsize = 32768;
  s->f_blocks = sim_dev.sd_total * 32;
  s->f_bfree = sim_dev.sd_free * 32;
  return 0;
}
extern "C" int rt_spi_msd_init(void) { return RT_EOK; }
static int rt_get_errno() { return errno; }

#define rt_device_find(name)    cardFind(name)
#define open(path, flags, mode) cardOpen(path, flags)
#define stat(path, st)          cardStat(path, st)
#define unlink(path)            cardUnlink(path)
#define opendir(path)           cardDir(path)
#define statfs(path, s)         cardSpace(s)
#include "../../../src/platform/SF32SDCard.cpp"
