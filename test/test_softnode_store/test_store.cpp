// Checks of the saved settings (variants/linux_node/store) without the firmware.
// Run: pio test -e native_softnode
//
// A node reads its settings once per process, and these checks are about what a NEW process finds on the
// disk. So every step runs in a child process of its own (run() / start()), and the test process itself
// never opens a namespace. A child never uses a unity macro: it answers with its exit code.
// Each check names its control: a deliberately wrong case that must be noticed.
#include <unity.h>

#include <Arduino.h>
#include <Preferences.h>
#include <nvs.h>
#include <port.h>

#include "../../variants/linux_node/checks/unit_child.h"

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <ftw.h>
#include <functional>
#include <linux/magic.h>
#include <poll.h>
#include <signal.h>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <sys/wait.h>
#include <unistd.h>

static_assert(!std::is_copy_constructible_v<Preferences> && !std::is_copy_assignable_v<Preferences>,
              "a copy would close the namespace of the object it came from");

// ---- files ---------------------------------------------------------------------------------------
static std::string g_work;   // scratch of this run in the system's temporary folder (TMPDIR), made new for each check
static std::string g_shm;    // scratch in memory, made by the one check that needs it

static bool exists(const std::string &path) { return access(path.c_str(), F_OK) == 0; }

static std::string readFile(const std::string &path) {
    std::string text;
    char buf[4096];
    ssize_t n;
    int fd = open(path.c_str(), O_RDONLY);
    while (fd >= 0 && (n = read(fd, buf, sizeof buf)) > 0) text.append(buf, (size_t)n);
    if (fd >= 0) close(fd);
    return text;
}

static void writeFile(const std::string &path, const std::string &text) {
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    TEST_ASSERT_TRUE_MESSAGE(fd >= 0 && write(fd, text.data(), text.size()) == (ssize_t)text.size(), path.c_str());
    close(fd);
}

static int openFolder(const char *path, const struct stat *, int type, struct FTW *) {
    if (type == FTW_D || type == FTW_DNR) chmod(path, 0700);
    return 0;
}
static int removeOne(const char *path, const struct stat *, int, struct FTW *) { return remove(path); }
static void removeTree(const std::string &path) {
    nftw(path.c_str(), openFolder, 16, FTW_PHYS);   // a check may have left a folder read-only
    nftw(path.c_str(), removeOne, 16, FTW_PHYS | FTW_DEPTH);
}

// A new node folder below `root` with its settings folder, so a check can put files there by hand.
static std::string nodeDir(const std::string &root, const char *name) {
    std::string dir = root + "/" + name;
    TEST_ASSERT_TRUE_MESSAGE(mkdir(dir.c_str(), 0700) == 0 && mkdir((dir + "/nvs").c_str(), 0700) == 0, dir.c_str());
    return dir;
}

// ---- child processes: fork() and kill() are in unit_child.h only -----------------------------------
using unit_child::finish;
using unit_child::stop;

// Starts `step` as a node process on the folder `dir`. Returns the child's id, or -1: then the caller
// fails its check. What the child writes to standard error goes to <g_work>/stderr.txt.
static pid_t start(const std::string &dir, const std::function<int()> &step) {
    return unit_child::start([&] {
        int err = open((g_work + "/stderr.txt").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (err < 0 || dup2(err, 2) < 0) return 99;
        std::string arg = "--dir=" + dir;
        char *argv[] = {(char *)"test_store", (char *)arg.c_str(), nullptr};
        port_init(2, argv);
        return step();
    });
}

static int run(const std::string &dir, const std::function<int()> &step) { return finish(start(dir, step)); }

void setUp() {
    std::string name = (std::filesystem::temp_directory_path() / "test_softnode_store-XXXXXX").string();
    TEST_ASSERT_NOT_NULL_MESSAGE(mkdtemp(&name[0]), name.c_str());
    g_work = name;
}

void tearDown() {   // also after a failed check: no child and no folder in memory stays behind
    unit_child::end_all();
    if (!g_shm.empty()) removeTree(g_shm);
    if (!g_work.empty()) removeTree(g_work);
    g_shm.clear();
    g_work.clear();
}

// ---- generations: 31 keys whose values all follow from one number ---------------------------------
static const int kItems = 30;
static std::string itemKey(int i) { return "k" + std::to_string(i); }
static std::string itemText(uint32_t gen, int i) { return "gen " + std::to_string(gen) + " item " + std::to_string(i); }
static void itemBlob(uint32_t gen, int i, uint8_t out[200]) {
    for (int n = 0; n < 200; n++) out[n] = (uint8_t)(gen + i + n);
}

static void putGen(Preferences &p, uint32_t gen) {
    p.putUInt("gen", gen);
    for (int i = 0; i < kItems; i++) {
        std::string key = itemKey(i);
        uint8_t blob[200];
        if (i % 3 == 0) p.putUInt(key.c_str(), gen * 1000 + i);
        else if (i % 3 == 1) p.putString(key.c_str(), itemText(gen, i).c_str());
        else { itemBlob(gen, i, blob); p.putBytes(key.c_str(), blob, sizeof blob); }
    }
}

// true when every key of the namespace is the one of generation `gen`
static bool isGen(Preferences &p, uint32_t gen) {
    bool ok = p.getUInt("gen", gen + 1) == gen;
    for (int i = 0; i < kItems; i++) {
        std::string key = itemKey(i);
        uint8_t want[200], got[200];
        if (i % 3 == 0) ok = ok && p.getUInt(key.c_str(), 0) == gen * 1000 + i;
        else if (i % 3 == 1) ok = ok && itemText(gen, i) == p.getString(key.c_str(), "").c_str();
        else { itemBlob(gen, i, want); ok = ok && p.getBytes(key.c_str(), got, sizeof got) == sizeof got && !memcmp(want, got, sizeof got); }
    }
    return ok;
}

// The steps a child runs. Exit codes: 0 = as asked, 1 = not, 2 = the namespace is not there.
static int saveGen(uint32_t gen) {
    Preferences p;
    if (!p.begin("Gen", false)) return 2;
    putGen(p, gen);
    p.end();
    return 0;
}
static int putGenAndLosePower(uint32_t gen) {
    Preferences p;
    if (!p.begin("Gen", false)) return 2;
    putGen(p, gen);
    _exit(0);   // the power goes before end()
}
// One object puts generation `gen` and another object opens and closes the namespace meanwhile. Then the
// power goes (`cut`), or the first object ends too.
static int putsWhileAnotherCloses(uint32_t gen, bool otherWrites, bool cut) {
    Preferences first, other;
    if (!first.begin("Gen", false)) return 2;
    putGen(first, gen);
    if (!other.begin("Gen", !otherWrites)) return 2;
    other.end();
    if (cut) _exit(0);
    first.end();
    return 0;
}
static int findsGen(uint32_t gen) {
    Preferences p;
    if (!p.begin("Gen", true)) return 2;
    return isGen(p, gen) ? 0 : 1;
}
// One whole generation, and it is `last` or the one after it.
static int findsOneGenFrom(uint32_t last) {
    Preferences p;
    if (!p.begin("Gen", true)) return 2;
    uint32_t gen = p.getUInt("gen", 0);
    return isGen(p, gen) && (gen == last || gen == last + 1) ? 0 : 1;
}

// ---- S1: the text form ----------------------------------------------------------------------------
static const char kOdd[] = " line1\nline2\r back\\slash \x01 \xc3\xbc end ";   // spaces at both ends, control bytes, UTF-8
static const float kFloats[] = {110.379135f, -0.0f, 1.17549435e-38f, 1e-45f, 3.40282347e+38f, INFINITY, NAN};
static const double kDoubles[] = {1.0 / 3, -0.0, 2.2250738585072014e-308, 5e-324, 1.7976931348623157e+308, INFINITY, NAN};
static const int kReals = sizeof kFloats / sizeof kFloats[0];

static void putIntegers(Preferences &p) {
    p.putChar("i8", INT8_MIN); p.putUChar("u8", UINT8_MAX); p.putUShort("u16", UINT16_MAX);
    p.putInt("i32", INT32_MIN); p.putUInt("u32", UINT32_MAX);
}
static void putTheRest(Preferences &p) {
    uint8_t all[256];
    for (int n = 0; n < 256; n++) all[n] = (uint8_t)n;
    for (int n = 0; n < kReals; n++) {
        p.putFloat(("f" + std::to_string(n)).c_str(), kFloats[n]);
        p.putDouble(("d" + std::to_string(n)).c_str(), kDoubles[n]);
    }
    p.putString("odd", kOdd); p.putString("empty", ""); p.putBytes("all", all, sizeof all); p.putBytes("none", all, 0);
}
static int saveTypes(bool otherOrder) {
    Preferences p;
    if (!p.begin("Types", false)) return 2;
    if (otherOrder) { putTheRest(p); putIntegers(p); } else { putIntegers(p); putTheRest(p); }
    p.end();
    return 0;
}
static int findsTypes() {
    Preferences p;
    uint8_t all[256], got[256];
    for (int n = 0; n < 256; n++) all[n] = (uint8_t)n;
    if (!p.begin("Types", true)) return 2;
    bool ok = p.getChar("i8") == INT8_MIN && p.getUChar("u8") == UINT8_MAX
              && p.getUShort("u16") == UINT16_MAX && p.getInt("i32") == INT32_MIN && p.getUInt("u32") == UINT32_MAX;
    for (int n = 0; n < kReals; n++) {
        float f = p.getFloat(("f" + std::to_string(n)).c_str());
        double d = p.getDouble(("d" + std::to_string(n)).c_str());
        ok = ok && !memcmp(&f, &kFloats[n], sizeof f) && !memcmp(&d, &kDoubles[n], sizeof d);
    }
    ok = ok && p.getString("odd", "") == kOdd && p.isKey("empty") && p.getString("empty", "x") == "";
    ok = ok && p.getBytes("all", got, sizeof got) == sizeof got && !memcmp(all, got, sizeof got);
    ok = ok && p.isKey("none") && p.getBytesLength("none") == 0;
    return ok ? 0 : 1;
}
static int findsAThird() {
    Preferences p;
    if (!p.begin("Types", true)) return 2;
    double third = 1.0 / 3, got = p.getDouble("third", 0);
    return memcmp(&third, &got, sizeof got) ? 1 : 0;
}

static void test_every_type_comes_back_bit_for_bit() {
    std::string a = nodeDir(g_work, "a"), b = nodeDir(g_work, "b"), c = nodeDir(g_work, "c");
    TEST_ASSERT_EQUAL_INT(0, run(a, [] { return saveTypes(false); }));
    TEST_ASSERT_EQUAL_INT(0, run(a, findsTypes));
    std::string text = readFile(a + "/nvs/Types.txt");
    TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "\nu32 u32 4294967295\n"));
    TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "\nu16 u16 65535\n"));
    TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "\ni32 i32 -2147483648\n"));
    TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "\ni8 i8 -128\n"));
    TEST_ASSERT_NOT_NULL(strstr(text.c_str(), "\nstr odd  line1\\nline2\\r back\\\\slash \\x01 \xc3\xbc end \n"));
    TEST_ASSERT_TRUE(text.size() > 7);
    TEST_ASSERT_EQUAL_STRING("end 23\n", text.c_str() + text.size() - 7);
    // the same settings, put in another order, give the same file
    TEST_ASSERT_EQUAL_INT(0, run(b, [] { return saveTypes(true); }));
    TEST_ASSERT_TRUE(text == readFile(b + "/nvs/Types.txt"));
    // control: the comparison is bit for bit. A third written by hand with all digits is found, with six not.
    writeFile(c + "/nvs/Types.txt", "dbl third 0.33333333333333331\nend 1\n");
    TEST_ASSERT_EQUAL_INT(0, run(c, findsAThird));
    writeFile(c + "/nvs/Types.txt", "dbl third 0.333333\nend 1\n");
    TEST_ASSERT_EQUAL_INT(1, run(c, findsAThird));
}

// ---- S2: a file that does not read as written stops the node and stays as it is -------------------
static int findsA() {
    Preferences p;
    if (!p.begin("Bad", true)) return 2;
    return p.getUChar("a", 0) == 1 ? 0 : 1;
}

static void test_damaged_file_stops_the_node_and_stays_untouched() {
    static const struct { std::string text; const char *line, *why; } kBad[] = {
        {"u8 a 1\nu8 b", " line 2:", "cut off inside a line"},
        {"u8 a 1\n", "Bad.txt:", "end line is missing"},
        {"u9 a 1\nend 1\n", " line 1:", "unknown type"},
        {"u8 a 256\nend 1\n", " line 1:", "does not fit the type"},
        {"i8 a -129\nend 1\n", " line 1:", "does not fit the type"},
        {"u32 a 18446744073709551616\nend 1\n", " line 1:", "does not fit the type"},
        {"u64 a 1\nend 1\n", " line 1:", "unknown type"},
        {"u8 a 1x\nend 1\n", " line 1:", "does not fit the type"},
        {"flt a 1e99\nend 1\n", " line 1:", "does not fit the type"},
        {"flt a -1e-60\nend 1\n", " line 1:", "does not fit the type"},
        {"dbl a 1e999\nend 1\n", " line 1:", "does not fit the type"},
        {"dbl a 1e-500\nend 1\n", " line 1:", "does not fit the type"},
        {"str a ab\\x00cd\nend 1\n", " line 1:", "does not fit the type"},
        {std::string("u8 a 1\0junk\nend 1\n", 18), " line 1:", "a NUL byte"},
        {"u8 SixteenCharsKey_ 1\nend 1\n", " line 1:", "not a key name"},
        {"u8 a 1\nu8 a 2\nend 2\n", " line 2:", "there twice"},
        {"u8 a 1\nend 1\nu8 b 1\n", " line 3:", "text after the end line"},
        {"u8 a 1\nend 2\n", " line 2:", "does not match the number of keys"},
    };
    int n = 0;
    for (const auto &bad : kBad) {
        std::string dir = nodeDir(g_work, ("bad" + std::to_string(n++)).c_str()), file = dir + "/nvs/Bad.txt";
        // leftovers of cut saves, one made before the file and one after it: folders list in either order
        const std::string cut1 = dir + "/nvs/Cut1.txt.tmp", cut2 = dir + "/nvs/Cut2.txt.tmp";
        writeFile(cut1, "u8 a");
        writeFile(file, bad.text);
        writeFile(cut2, "u8 a");
        TEST_ASSERT_EQUAL_INT_MESSAGE(78, run(dir, findsA), bad.why);
        TEST_ASSERT_TRUE_MESSAGE(exists(cut1) && exists(cut2), "the refused start removed a file");
        std::string said = readFile(g_work + "/stderr.txt");
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), file.c_str()), bad.why);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), bad.line), bad.why);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), bad.why), said.c_str());
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "changed nothing; repair or remove that file"),
                                     said.c_str());
        TEST_ASSERT_TRUE_MESSAGE(readFile(file) == bad.text, bad.why);
        // control: the same file repaired by hand reads
        writeFile(file, "u8 a 1\nend 1\n");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, run(dir, findsA), bad.why);
        TEST_ASSERT_FALSE_MESSAGE(exists(cut1) || exists(cut2), "a leftover stayed");
    }
    // a copy a person left beside the file: its name is no namespace name
    std::string dir = nodeDir(g_work, "copy"), copy = dir + "/nvs/Bad (copy).txt";
    writeFile(dir + "/nvs/Bad.txt", "u8 a 1\nend 1\n");
    writeFile(copy, "u8 a 1\nend 1\n");
    TEST_ASSERT_EQUAL_INT(78, run(dir, findsA));
    TEST_ASSERT_NOT_NULL(strstr(readFile(g_work + "/stderr.txt").c_str(), (copy + ": the file name is not a namespace name").c_str()));
}

// ---- a settings folder that cannot be listed stops the node and stays as it is ---------------------
// The checks' own readdir(): it is the C library's, but for a child that sets g_listingFails. There it
// answers as a failing disk does: no entry, and errno says why.
static bool g_listingFails = false;
struct dirent *readdir(DIR *folder) {
    static const auto real = (struct dirent *(*)(DIR *))dlsym(RTLD_NEXT, "readdir");
    if (!g_listingFails) return real(folder);
    errno = EIO;
    return nullptr;
}

static int savesWhileTheListingFails() {
    g_listingFails = true;
    Preferences p;
    if (!p.begin("Bad", false)) return 2;
    p.putUChar("a", 2);
    p.end();
    return 0;
}

static void test_folder_that_cannot_be_listed_stops_the_node_and_stays_untouched() {
    const std::string dir = nodeDir(g_work, "unlisted"), file = dir + "/nvs/Bad.txt", text = "u8 a 1\nu8 b 7\nend 2\n";
    writeFile(file, text);
    TEST_ASSERT_EQUAL_INT(78, run(dir, savesWhileTheListingFails));
    std::string said = readFile(g_work + "/stderr.txt");
    const std::string fault =
        dir + "/nvs: " + strerror(EIO) + ". The node does not start; check the permissions and the disk.";
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), fault.c_str()), said.c_str());
    TEST_ASSERT_TRUE(readFile(file) == text);
    // control: the same folder, listed by the C library, reads
    TEST_ASSERT_EQUAL_INT(0, run(dir, findsA));
}

// ---- a new settings folder that did not reach the disk ----------------------------------------------
// The checks' own fsync(), as readdir() above: a child that sets g_syncFails has a disk that fails.
static bool g_syncFails = false;
int fsync(int fd) {
    static const auto real = (int (*)(int))dlsym(RTLD_NEXT, "fsync");
    if (!g_syncFails) return real(fd);
    errno = EIO;
    return -1;
}

static void test_new_folder_that_is_not_synced_stops_every_start_until_it_is() {
    const std::string dir = nodeDir(g_work, "unsynced");
    TEST_ASSERT_EQUAL_INT(0, rmdir((dir + "/nvs").c_str()));
    for (int start = 1; start <= 2; start++) {   // the second one finds the folder that the first one made
        TEST_ASSERT_EQUAL_INT(78, run(dir, [] { g_syncFails = true; return saveGen(1); }));
        TEST_ASSERT_EQUAL_STRING(("saved settings: " + dir + "/nvs: " + strerror(EIO) +
                                  ". The node does not start; check the permissions and the disk.\n").c_str(),
                                 readFile(g_work + "/stderr.txt").c_str());
    }
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(1); }));   // control: the disk works again
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(1); }));
}

// ---- S3, S5, S7: restart, power cut before the save, leftover of a cut save -----------------------
static void test_values_survive_a_restart() {
    std::string dir = nodeDir(g_work, "n");
    TEST_ASSERT_EQUAL_INT(0, rmdir((dir + "/nvs").c_str()));   // a new node: the store makes its folder itself
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(7); }));
    TEST_ASSERT_EQUAL_INT(1, run(dir, [] { return findsGen(8); }));   // control: the finder can say no
    struct stat st;   // the file holds the WiFi password
    TEST_ASSERT_EQUAL_INT(0, stat((dir + "/nvs/Gen.txt").c_str(), &st));
    TEST_ASSERT_EQUAL_HEX32(0600, st.st_mode & 0777);
}

static void test_power_cut_before_the_save_keeps_the_old_file_whole() {
    std::string dir = nodeDir(g_work, "n");
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return putGenAndLosePower(8); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(7); }));
    TEST_ASSERT_EQUAL_INT(1, run(dir, [] { return findsGen(8); }));   // control: a put without end() is not there
    // nor does the end() of another object save what the first one has not ended
    for (bool otherWrites : {false, true}) {
        TEST_ASSERT_EQUAL_INT(0, run(dir, [=] { return putsWhileAnotherCloses(8, otherWrites, true); }));
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, run(dir, [] { return findsGen(7); }), otherWrites ? "a writer closed" : "a reader closed");
    }
    // control: the end() of the last object that writes does save
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return putsWhileAnotherCloses(8, true, false); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(8); }));
}

static void test_leftover_of_a_cut_save_is_removed_at_the_next_start() {
    std::string dir = nodeDir(g_work, "n"), tmp = dir + "/nvs/Gen.txt.tmp";
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    const std::string first = dir + "/nvs/New.txt.tmp";   // the first save of a namespace was cut: no New.txt
    const char *const kNotOurs[] = {"editor.tmp", "Gen.tmp", "has space.txt.tmp", ".txt.tmp", "Gen.txt.tmp.tmp"};
    writeFile(tmp, "u32 gen 8\nu32 k0 80");
    writeFile(first, "u8 a");
    for (const char *name : kNotOurs) writeFile(dir + "/nvs/" + name, "mine");
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(7); }));
    TEST_ASSERT_FALSE(exists(tmp) || exists(first));
    for (const char *name : kNotOurs) TEST_ASSERT_TRUE_MESSAGE(exists(dir + "/nvs/" + name), name);
}

// The firmware's factory reset is a clear() of a saved namespace, an emptied list a remove() of its key.
static int clearOrRemove(bool all) {
    Preferences p;
    if (!p.begin("Gen", false)) return 2;
    bool ok = all ? p.clear() : p.remove("k0");
    p.end();
    return ok ? 0 : 1;
}
// 0 when exactly `gone` (a key) is missing from generation 7, or, for nullptr, every key.
static int findsWithout(const char *gone) {
    Preferences p;
    if (!p.begin("Gen", true)) return 2;
    bool ok = p.isKey("gen") == (gone != nullptr);
    for (int i = 0; i < kItems; i++) ok = ok && p.isKey(itemKey(i).c_str()) == (gone != nullptr && itemKey(i) != gone);
    return ok ? 0 : 1;
}
static void test_removed_and_cleared_keys_stay_gone_after_a_restart() {
    std::string dir = nodeDir(g_work, "n");
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(1, run(dir, [] { return findsWithout("k0"); }));   // control: the key is there before
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return clearOrRemove(false); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsWithout("k0"); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return clearOrRemove(true); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsWithout(nullptr); }));
}

// ---- S4: nothing is written when nothing changed --------------------------------------------------
static void test_same_values_write_nothing() {
    std::string dir = nodeDir(g_work, "n"), file = dir + "/nvs/Gen.txt";
    struct stat first, second, third;
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, stat(file.c_str(), &first));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, stat(file.c_str(), &second));
    TEST_ASSERT_TRUE(first.st_ino == second.st_ino && first.st_mtim.tv_sec == second.st_mtim.tv_sec
                     && first.st_mtim.tv_nsec == second.st_mtim.tv_nsec);
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(8); }));   // control: new values give a new file
    TEST_ASSERT_EQUAL_INT(0, stat(file.c_str(), &third));
    TEST_ASSERT_TRUE(first.st_ino != third.st_ino);
}

// ---- S6: a kill at any moment of a save -----------------------------------------------------------
// The writer of the kill rounds: generation after generation, each finished save reported through the pipe.
// It ends by itself after 2,000 generations; the kill comes long before.
static int saveOnAndOn(int report) {
    Preferences p;
    if (!p.begin("Gen", true)) return 2;
    uint32_t gen = p.getUInt("gen", 0);
    p.end();
    for (int n = 0; n < 2000; n++) {
        p.begin("Gen", false);
        putGen(p, ++gen);
        p.end();
        if (write(report, &gen, sizeof gen) != (ssize_t)sizeof gen) return 1;
    }
    return 0;
}
// The control's writer: what a save without the temporary file does. It reports the generation that is
// on the disk, cuts the file itself to half, and waits for the kill.
static int saveWithoutTemporaryFile(const std::string &file, int report) {
    Preferences p;
    if (!p.begin("Gen", true)) return 2;
    uint32_t gen = p.getUInt("gen", 0);
    p.end();
    struct stat st;
    if (stat(file.c_str(), &st) != 0 || truncate(file.c_str(), st.st_size / 2) != 0) return 1;
    if (write(report, &gen, sizeof gen) != (ssize_t)sizeof gen) return 1;
    for (;;) pause();
}

// One round: start the writer, wait until it reports a finished save, wait 0 to 30 ms more (from the round
// number), end it with `sig`, then a new process must find one whole generation: the last one reported or
// the one after it. Returns false when it does not. `last` and `metTmp` are counted up.
static bool killRound(const std::string &dir, int round, int sig, bool safeWriter, uint32_t &last, int &metTmp) {
    std::string file = dir + "/nvs/Gen.txt";
    int fds[2];
    if (pipe(fds) != 0) return false;
    pid_t pid = start(dir, [&] {
        close(fds[0]);
        return safeWriter ? saveOnAndOn(fds[1]) : saveWithoutTemporaryFile(file, fds[1]);
    });
    close(fds[1]);
    struct pollfd first = {fds[0], POLLIN, 0};
    bool reported = pid > 0 && poll(&first, 1, 60000) == 1 && (first.revents & POLLIN);
    if (reported) usleep((useconds_t)(round * 7919 % 30000));
    stop(pid, sig);
    bool ended = finish(pid) == 128 + sig;   // by the signal: a writer that ended by itself proves nothing
    if (exists(file + ".tmp")) metTmp++;
    uint32_t gen;
    while (read(fds[0], &gen, sizeof gen) == (ssize_t)sizeof gen) last = gen;
    close(fds[0]);
    return reported && ended && run(dir, [&] { return findsOneGenFrom(last); }) == 0 && !exists(file + ".tmp");
}

// `rounds` kill rounds on a folder below `root`; returns how many rounds met a save under way (its temporary file).
static int killRounds(const std::string &root, const char *name, int rounds, int sig) {
    std::string dir = nodeDir(root, name);
    uint32_t last = 0;
    int metTmp = 0;
    char line[160];
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(1); }));
    for (int round = 1; round <= rounds; round++) {
        snprintf(line, sizeof line, "round %d with signal %d, last finished save %u", round, sig, (unsigned)last);
        TEST_ASSERT_TRUE_MESSAGE(killRound(dir, round, sig, true, last, metTmp), line);
    }
    snprintf(line, sizeof line, "%s: %d rounds with signal %d, %u generations written, %d rounds met a save under way",
             dir.c_str(), rounds, sig, (unsigned)last - 1, metTmp);
    TEST_MESSAGE(line);
    TEST_ASSERT_TRUE_MESSAGE(last - 1 >= 20, "the writer got no time to save");
    return metTmp;
}

static void test_kill_during_saves_leaves_one_whole_generation() {
    int metTmp = killRounds(g_work, "kill", 100, SIGKILL);
    killRounds(g_work, "term", 20, SIGTERM);
    struct statfs fs;
    TEST_ASSERT_EQUAL_INT(0, statfs(g_work.c_str(), &fs));
    if (fs.f_type == TMPFS_MAGIC || fs.f_type == RAMFS_MAGIC)   // "ignored": pio shows that, not a plain message
        TEST_IGNORE_MESSAGE("the temporary folder lies in memory: set TMPDIR to a folder on a disk to prove the saves there");
    TEST_ASSERT_TRUE_MESSAGE(metTmp >= 1, "on a disk no kill met a save: the rounds proved nothing");
}

static void test_kill_rounds_notice_a_broken_file() {   // the two controls of the kill rounds
    std::string dir = nodeDir(g_work, "n"), file = dir + "/nvs/Gen.txt";
    uint32_t last = 0;
    int metTmp = 0;
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_TRUE(killRound(dir, 1, SIGKILL, true, last, metTmp));
    // (a) the same round with a writer that saves without the temporary file fails
    TEST_ASSERT_FALSE(killRound(dir, 1, SIGKILL, false, last, metTmp));
    // (b) a file that reads but holds one line of another generation is not "one generation"
    std::string other = nodeDir(g_work, "other"), text;
    TEST_ASSERT_EQUAL_INT(0, run(other, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, run(other, [] { return findsOneGenFrom(7); }));
    text = readFile(other + "/nvs/Gen.txt");
    size_t at = text.find("u32 k0 7000\n");
    TEST_ASSERT_TRUE(at != std::string::npos);
    writeFile(other + "/nvs/Gen.txt", text.replace(at, 12, "u32 k0 8000\n"));
    TEST_ASSERT_EQUAL_INT(1, run(other, [] { return findsOneGenFrom(7); }));
}

// ---- S8: a save that fails ------------------------------------------------------------------------
// Puts generation 7 while the settings folder is read-only, so the save at end() fails. Then:
// `openAgain` false: the values must still be readable here; that reading ends with a second failed save.
// `openAgain` true: the folder is made writable and the next end() must write everything.
static int saveIntoReadOnlyFolder(const std::string &nvs, bool openAgain) {
    Preferences p;
    if (!p.begin("Gen", false)) return 2;
    putGen(p, 7);
    chmod(nvs.c_str(), 0500);
    p.end();
    if (openAgain) chmod(nvs.c_str(), 0700);
    if (!p.begin("Gen", true)) return 2;
    bool ok = isGen(p, 7);
    p.end();
    return ok ? 0 : 1;
}

// Puts generation 8 while no file may grow beyond 1 KB: like a full disk, the write stops half way.
static int saveOnFullDisk() {
    signal(SIGXFSZ, SIG_IGN);
    struct rlimit full = {1024, RLIM_INFINITY};
    if (setrlimit(RLIMIT_FSIZE, &full) != 0) return 3;
    return saveGen(8);
}

static int countOf(const std::string &text, const char *part) {
    int n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) n++;
    return n;
}

static void test_failed_save_is_logged_and_tried_again() {
    if (geteuid() == 0) TEST_IGNORE_MESSAGE("not as root: a read-only folder does not stop root");
    std::string a = nodeDir(g_work, "a"), b = nodeDir(g_work, "b");
    // the folder stays read-only: the node goes on, its values are readable, each failed save logs one line
    TEST_ASSERT_EQUAL_INT(0, run(a, [&] { return saveIntoReadOnlyFolder(a + "/nvs", false); }));
    std::string said = readFile(g_work + "/stderr.txt");
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, countOf(said, "cannot write"), said.c_str());
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, countOf(said, "\n"), said.c_str());
    TEST_ASSERT_FALSE(exists(a + "/nvs/Gen.txt.tmp"));
    TEST_ASSERT_EQUAL_INT(2, run(a, [] { return findsGen(7); }));   // control: nothing was saved while it failed
    // the folder is writable again: the next end() writes all, a new process finds it
    TEST_ASSERT_EQUAL_INT(0, run(b, [&] { return saveIntoReadOnlyFolder(b + "/nvs", true); }));
    TEST_ASSERT_EQUAL_INT(0, run(b, [] { return findsGen(7); }));
}

static void test_full_disk_keeps_the_old_file_whole() {
    std::string dir = nodeDir(g_work, "n");
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, saveOnFullDisk));
    std::string said = readFile(g_work + "/stderr.txt");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, countOf(said, "cannot write"), said.c_str());
    TEST_ASSERT_FALSE(exists(dir + "/nvs/Gen.txt.tmp"));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(7); }));
}

// ---- S9: like NVS on the board ---------------------------------------------------------------------
static int g_bad = 0;
static void ck(bool ok, const char *what) {
    if (!ok) { printf("store interface: WRONG: %s\n", what); g_bad++; }
}

// phase 1 puts, phase 2 is the same folder after a restart. `wrong` turns one expectation round: the control.
static int interfaceCases(int phase, bool wrong) {
    Preferences a, b;
    uint8_t blob[300], got[300];
    for (int n = 0; n < 300; n++) blob[n] = (uint8_t)(n * 7);
    nvs_stats_t st;

    if (phase == 1) {
        ck(!a.begin("Missing", true), "read-only begin of a missing namespace fails");
        ck(!a.begin("has space", false) && !a.begin("SixteenCharsLong", false), "bad namespace names fail");
        ck(a.begin("Api", false), "read-write begin makes the namespace");
        ck(!a.begin("Api", false), "a second begin on the same object fails");
        ck(a.putUChar("u8", 200) == 1 && a.putInt("i32", -5) == 4, "integer puts return their size");
        ck(a.putUInt("u32", UINT32_MAX) == 4 && a.putUShort("u16", 300) == 2 && a.putChar("i8", -7) == 1, "more integer sizes");
        ck(a.putString("s", "abc") == 3 && a.putString("empty", "") == 0, "putString returns the length, 0 for the empty string");
        ck(a.putBytes("blob", blob, sizeof blob) == sizeof blob, "putBytes returns the length");
        ck(a.putFloat("f", 1.1f) == 4 && a.putDouble("d", 1e-300 / 3) == 8 && a.putBool("yes", true) == 1, "float, double, bool");
        ck(a.putInt("FifteenCharsKey", 1) == 4, "a key of 15 characters is stored");
        ck((a.putInt("SixteenCharsKey_", 1) == 4) == wrong && a.isKey("SixteenCharsKey_") == wrong, "a key of 16 characters is refused");
        ck(a.putInt("two words", 1) == 0 && a.putInt("", 1) == 0, "a key with a space or no key is refused");
        ck(a.getInt("nokey", 42) == 42 && a.getUInt("i32", 42) == 42 && a.getString("i32", "dflt") == "dflt", "missing key or other type gives the default");
        ck(b.begin("Api", false) && b.getInt("i32", 0) == -5, "a second object on the namespace sees the put at once");
        ck(b.putInt("fromB", 9) == 4 && a.getInt("fromB", 0) == 9, "and the other way round");
        ck(a.getBytesLength("blob") == 300 && a.getBytes("blob", got, 299) == 0 && a.getBytes("blob", got, 300) == 300
               && !memcmp(blob, got, 300), "blob round trip, a short buffer gives 0");
        ck(a.putInt("gone", 1) == 4 && a.remove("gone") && !a.isKey("gone") && !a.remove("gone"), "remove");
        b.end();
        ck(b.begin("Api", true) && b.putInt("ro", 1) == 0 && !b.remove("s") && !b.clear() && b.getInt("i32", 0) == -5, "a read-only object reads and changes nothing");
        ck(b.freeEntries() > 0 && nvs_get_stats(NULL, &st) == ESP_OK && st.namespace_count == 1 && st.used_entries == 1 + 13
               && st.free_entries == st.total_entries - st.used_entries && b.freeEntries() == st.free_entries, "storage figures count namespaces and keys");
        b.end();
        ck(b.begin("Wiped", false) && b.putInt("x", 1) == 4 && b.clear() && !b.isKey("x"), "clear");
        b.end();
        ck(b.begin("Empty", false), "a namespace that stays empty");
        b.end();
        ck(a.putString("cut", String("x\0y", 3)) == 1, "a String is stored up to its first NUL");
        a.end();
    } else {
        ck(!a.begin("Missing", true), "the refused begins left nothing behind");
        ck(a.begin("Empty", true), "the empty namespace is there after the restart");
        a.end();
        ck(a.begin("Wiped", true) && !a.isKey("x"), "the cleared namespace is there and empty");
        a.end();
        ck(a.begin("Api", true), "namespace Api after the restart");
        ck(a.getUChar("u8", 0) == 200 && a.getInt("i32", 0) == -5 && a.getUInt("u32", 0) == UINT32_MAX
               && a.getUShort("u16", 0) == 300 && a.getChar("i8", 0) == -7, "integers after the restart");
        ck(a.getString("cut", "") == "x", "the String with a NUL after the restart");
        ck(a.getString("s", "") == "abc" && a.isKey("empty") && a.getString("empty", "dflt") == "", "strings after the restart");
        ck(a.getBytes("blob", got, 300) == 300 && !memcmp(blob, got, 300), "blob after the restart");
        ck(a.getFloat("f", 0) == 1.1f && a.getDouble("d", 0) == 1e-300 / 3 && a.getBool("yes", false), "float and double after the restart");
        ck(a.getInt("FifteenCharsKey", 0) == 1 && a.getInt("fromB", 0) == 9 && !a.isKey("gone") && !a.isKey("ro"), "the rest after the restart");
        ck((nvs_get_stats(NULL, &st) == ESP_OK && st.namespace_count == 3 && st.used_entries == 3 + 14) != wrong, "storage figures after the restart");
        a.end();
    }
    fflush(stdout);
    return g_bad ? 1 : 0;
}

static void test_interface_behaves_like_nvs() {
    std::string dir = nodeDir(g_work, "n"), control = nodeDir(g_work, "control");
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return interfaceCases(1, false); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return interfaceCases(2, false); }));
    // control: one expectation turned round is noticed, before and after the restart (each prints one WRONG line)
    TEST_ASSERT_EQUAL_INT(1, run(control, [] { return interfaceCases(1, true); }));
    TEST_ASSERT_EQUAL_INT(1, run(dir, [] { return interfaceCases(2, true); }));
}

// ---- S10: the folder may lie in memory -------------------------------------------------------------
static void test_folder_in_memory_works_the_same() {   // no control of its own: the same code path as above
    char name[] = "/dev/shm/softnode-store-XXXXXX";
    if (!mkdtemp(name)) TEST_IGNORE_MESSAGE("no /dev/shm on this system");
    g_shm = name;
    std::string dir = nodeDir(g_shm, "n");
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return saveGen(7); }));
    TEST_ASSERT_EQUAL_INT(0, run(dir, [] { return findsGen(7); }));
    killRounds(g_shm, "kill", 20, SIGKILL);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_every_type_comes_back_bit_for_bit);
    RUN_TEST(test_damaged_file_stops_the_node_and_stays_untouched);
    RUN_TEST(test_folder_that_cannot_be_listed_stops_the_node_and_stays_untouched);
    RUN_TEST(test_new_folder_that_is_not_synced_stops_every_start_until_it_is);
    RUN_TEST(test_values_survive_a_restart);
    RUN_TEST(test_power_cut_before_the_save_keeps_the_old_file_whole);
    RUN_TEST(test_leftover_of_a_cut_save_is_removed_at_the_next_start);
    RUN_TEST(test_removed_and_cleared_keys_stay_gone_after_a_restart);
    RUN_TEST(test_same_values_write_nothing);
    RUN_TEST(test_kill_during_saves_leaves_one_whole_generation);
    RUN_TEST(test_kill_rounds_notice_a_broken_file);
    RUN_TEST(test_failed_save_is_logged_and_tried_again);
    RUN_TEST(test_full_disk_keeps_the_old_file_whole);
    RUN_TEST(test_interface_behaves_like_nvs);
    RUN_TEST(test_folder_in_memory_works_the_same);
    return UNITY_END();
}
