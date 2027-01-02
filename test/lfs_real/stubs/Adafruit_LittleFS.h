// The real LittleFS of the nRF52 core on a RAM disk with the RAK4631's layout (224 blocks of 128 bytes), behind the
// few calls of Adafruit_LittleFS that src/nrf52/settings_store_nrf52.cpp uses. Open modes as in the Adafruit library:
// FILE_O_WRITE creates the file and appends.
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>
extern "C" {
#include "lfs.h"
}
class Adafruit_LittleFS;
namespace Adafruit_LittleFS_Namespace
{
enum { FILE_O_READ = 0, FILE_O_WRITE = 1 };
class File
{
public:
	explicit File(Adafruit_LittleFS &fs) : fs_(&fs) {}
	File(const File &) = default;
	bool open(char const *path, uint8_t mode);
	operator bool() const { return open_; }
	bool isDirectory() const { return dir_; }
	char const *name() const { return name_.c_str(); }
	File openNextFile(uint8_t = FILE_O_READ) { return File(*fs_); }   // the file list is not under test
	uint32_t size();
	int read(void *buf, size_t n);
	size_t write(const void *buf, size_t n);
	void flush();
	void close();

private:
	friend class ::Adafruit_LittleFS;
	Adafruit_LittleFS *fs_;
	lfs_file_t f_ = {};
	std::string name_;
	bool open_ = false, dir_ = false;
};
} // namespace Adafruit_LittleFS_Namespace

class Adafruit_LittleFS
{
public:
	lfs_t lfs = {};
	lfs_t *_getFS() { return &lfs; }
	void _lockFS() {}
	void _unlockFS() {}
	bool begin() { return true; }
	bool remove(char const *p) { return lfs_remove(&lfs, p) == 0; }
	bool rename(char const *a, char const *b) { lastRename = lfs_rename(&lfs, a, b); falseRenames += lastRename == LFS_ERR_NOSPC; return lastRename == 0; }
	Adafruit_LittleFS_Namespace::File open(char const *, uint8_t = 0)
	{
		Adafruit_LittleFS_Namespace::File f(*this);
		f.open_ = f.dir_ = true;
		return f;
	}
	int lastRename = 0, falseRenames = 0;
};

namespace Adafruit_LittleFS_Namespace
{
inline bool File::open(char const *p, uint8_t mode)
{
	name_ = p;
	open_ = lfs_file_open(&fs_->lfs, &f_, p, mode == FILE_O_WRITE ? LFS_O_RDWR | LFS_O_CREAT : LFS_O_RDONLY) == 0;
	if (open_ && mode == FILE_O_WRITE)
		lfs_file_seek(&fs_->lfs, &f_, 0, LFS_SEEK_END);
	return open_;
}
inline uint32_t File::size() { return (uint32_t)lfs_file_size(&fs_->lfs, &f_); }
inline int File::read(void *b, size_t n) { return lfs_file_read(&fs_->lfs, &f_, b, n); }
inline size_t File::write(const void *b, size_t n)
{
	const lfs_ssize_t w = lfs_file_write(&fs_->lfs, &f_, b, n);
	return w < 0 ? 0 : (size_t)w;
}
inline void File::flush() { lfs_file_sync(&fs_->lfs, &f_); }
inline void File::close()
{
	if (open_ && !dir_)
		lfs_file_close(&fs_->lfs, &f_);
	open_ = dir_ = false;
}
} // namespace Adafruit_LittleFS_Namespace
