// LFS-RENAME-01: writeFileAtomic() of the firmware on the real LittleFS, for every fill of the folder. Run by
// tools/tests/test_lfs_rename.py. Prints one line "layouts=.. false_renames=.. lost=.. damaged=.. leftovers=.. max_used=..".
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include "InternalFileSystem.h"
#include "nrf52/settings_store_nrf52.h"
using namespace Adafruit_LittleFS_Namespace;
s_meshcom_settings meshcom_settings;

static constexpr int kBlock = 128, kBlocks = 224;
static uint8_t disk[kBlock * kBlocks];
static int rd(const lfs_config *, lfs_block_t b, lfs_off_t o, void *p, lfs_size_t n) { memcpy(p, disk + b * kBlock + o, n); return 0; }
static int pr(const lfs_config *, lfs_block_t b, lfs_off_t o, const void *p, lfs_size_t n) { memcpy(disk + b * kBlock + o, p, n); return 0; }
static int er(const lfs_config *, lfs_block_t b) { memset(disk + b * kBlock, 0xff, kBlock); return 0; }
static int sy(const lfs_config *) { return 0; }
static lfs_config cfg;
extern "C" void *pvPortMalloc(size_t n) { return malloc(n); }
extern "C" void vPortFree(void *p) { free(p); }

static std::string get(const char *p)
{
	File f(InternalFS);
	if (!f.open(p, FILE_O_READ))
		return "<none>";
	std::string s(f.size(), 0);
	f.read(&s[0], s.size());
	f.close();
	return s;
}
static void put(const std::string &p, const std::string &d)
{
	File f(InternalFS);
	f.open(p.c_str(), FILE_O_WRITE);
	f.write(d.data(), d.size());
	f.close();
}
static int cb(void *n, lfs_block_t) { ++*(int *)n; return 0; }
static int used() { int n = 0; lfs_traverse(&InternalFS.lfs, cb, &n); return n; }
static int tmpEntries()
{
	lfs_dir_t d;
	lfs_info i;
	int n = 0;
	lfs_dir_open(&InternalFS.lfs, &d, "/");
	while (lfs_dir_read(&InternalFS.lfs, &d, &i) > 0)
		n += strstr(i.name, ".tmp") != nullptr;
	lfs_dir_close(&InternalFS.lfs, &d);
	return n;
}

int main()
{
	cfg.read = rd; cfg.prog = pr; cfg.erase = er; cfg.sync = sy;
	cfg.read_size = cfg.prog_size = cfg.block_size = kBlock; cfg.block_count = kBlocks; cfg.lookahead = 128;
	int layouts = 0, lost = 0, damaged = 0, left = 0, maxUsed = 0;
	for (int files = 0; files < 6; files++)
		for (int len = 1; len < 60; len++)
		{
			memset(disk, 0xff, sizeof disk);
			lfs_format(&InternalFS.lfs, &cfg);
			lfs_mount(&InternalFS.lfs, &cfg);
			lfs_mkdir(&InternalFS.lfs, "/adafruit");
			std::string names[6];
			for (int i = 0; i < files; i++)
				put(names[i] = "/f" + std::to_string(i) + std::string(i ? 8 : len, 'x'), "keep" + std::to_string(i));
			std::string rec(2037, 's');
			struct { const char *path, *tmp; } t[] = {{"/MeshCom-Settings-Store", "/MeshCom-Settings-Store.tmp"},
				{"/counters.txt", "/counters.txt.tmp"}, {"/legacy_blob.crc", "/legacy_blob.crc.tmp"}, {"/alt_mig", "/alt_mig.tmp"}};
			for (int k = 0; k < 15; k++)   // the same start, no mount in between
				for (const auto &x : t)
				{
					rec[7] = (char)('a' + k);
					const std::string d = x.path[1] == 'M' ? rec : "v" + std::to_string(k);
					const bool ok = writeFileAtomic(x.path, x.tmp, d.data(), d.size());
					lost += !ok || get(x.path) != d;
					maxUsed = used() > maxUsed ? used() : maxUsed;
				}
			lfs_unmount(&InternalFS.lfs);
			lfs_mount(&InternalFS.lfs, &cfg);
			rec[7] = (char)('a' + 14);
			damaged += get(t[0].path) != rec || get(t[1].path) != "v14";
			for (int i = 0; i < files; i++)
				damaged += get(names[i].c_str()) != "keep" + std::to_string(i);
			left += tmpEntries();
			lfs_unmount(&InternalFS.lfs);
			layouts++;
		}
	printf("layouts=%d false_renames=%d lost=%d damaged=%d leftovers=%d max_used=%d\n", layouts, InternalFS.falseRenames, lost, damaged, left, maxUsed);
	return 0;
}
