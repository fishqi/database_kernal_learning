#include <sys/resource.h>
#include <csignal>
#include <sys/stat.h>
#include <limits>
#include <cerrno>
#include <random>
#include "DiskManager.h"
#include "SlotPage.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace {
class DiskManagerTest : public ::testing::Test {
protected:
    char dir[64] = "/tmp/diskmanager-XXXXXX";
    std::string path;
    DiskManager db;
    std::array<char, PAGE_SIZE> page{};

    void SetUp() override {
        ASSERT_NE(nullptr, mkdtemp(dir));
        path = std::string(dir) + "/test.db";
    }
    void TearDown() override {
        if (db.IsOpen()) db.CloseDatabase();
        if (!path.empty()) {
            unlink(path.c_str());
            rmdir(dir);
        }
    }
};

TEST_F(DiskManagerTest, Lifecycle) {
    EXPECT_FALSE(db.OpenDatabase(nullptr));
    EXPECT_FALSE(db.CreateDatabase(""));
    EXPECT_FALSE(db.OpenDatabase(path.c_str()));
    EXPECT_FALSE(db.Sync());
    EXPECT_FALSE(db.WritePage(0, page.data()));
    EXPECT_FALSE(db.ReadPage(0, page.data()));
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    EXPECT_FALSE(db.IsOpen());
    EXPECT_FALSE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    EXPECT_FALSE(db.OpenDatabase(path.c_str()));
    EXPECT_TRUE(db.IsOpen());
    EXPECT_FALSE(db.WritePage(0, nullptr));
    EXPECT_FALSE(db.ReadPage(0, nullptr));
    EXPECT_TRUE(db.CloseDatabase());
    EXPECT_FALSE(db.CloseDatabase());
}

TEST_F(DiskManagerTest, BinaryPagesSurviveReopen) {
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    page.back() = 'a';
    ASSERT_TRUE(db.WritePage(0, page.data()));
    auto second = page;
    second[100] = 'b';
    ASSERT_TRUE(db.WritePage(1, second.data()));
    page[4] = 'c';
    ASSERT_TRUE(db.WritePage(0, page.data()));
    ASSERT_TRUE(db.Sync());
    ASSERT_TRUE(db.CloseDatabase());
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    decltype(page) result{};
    ASSERT_TRUE(db.ReadPage(1, result.data()));
    EXPECT_EQ(second, result);
    ASSERT_TRUE(db.ReadPage(0, result.data()));
    EXPECT_EQ(page, result);
    EXPECT_FALSE(db.ReadPage(2, result.data()));
    EXPECT_EQ(page, result);
}

TEST_F(DiskManagerTest, RejectPartialPage) {
    File file;
    ASSERT_EQ(0, file.CreateFile(path.c_str()));
    ASSERT_EQ(0, file.OpenFile(path.c_str()));
    ASSERT_EQ(7, file.Write(page.data(), 7));
    ASSERT_EQ(0, file.Close());
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    page.fill('x');
    auto before = page;
    EXPECT_FALSE(db.ReadPage(0, page.data()));
    EXPECT_EQ(before, page);
}

TEST_F(DiskManagerTest, SlotPageRoundTrip) {
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    Page p(page.data());
    p.Init(0, PAGE_TYPE_SLOT);
    SlotPage slots;
    ASSERT_EQ(0, slots.Init(&p));
    ASSERT_EQ(0, slots.InsertData("k", 1, "v", 1));
    ASSERT_TRUE(db.WritePage(0, p.GetData()));
    p.Reset();
    ASSERT_TRUE(db.ReadPage(0, p.GetData()));
    EXPECT_EQ(PAGE_TYPE_SLOT, p.GetPageType());
    char value[PAGE_SIZE]{};
    uint32_t size = sizeof(value);
    ASSERT_EQ(0, slots.FindKey("k", 1, value, size));
    EXPECT_EQ(1u, size);
    EXPECT_EQ('v', value[0]);
}

TEST(DiskManagerOffset, LargePageId) {
    long offset;
    EXPECT_FALSE(DiskManager::PageidToOffset(0, nullptr));
    ASSERT_TRUE(DiskManager::PageidToOffset(UINT32_MAX, &offset));
    EXPECT_EQ(4096LL * UINT32_MAX, offset);
}
}

TEST_F(DiskManagerTest, RejectSpecialFilesAndRecover) {
    EXPECT_FALSE(db.OpenDatabase(dir));
    EXPECT_FALSE(db.OpenDatabase("/dev/null"));
    EXPECT_FALSE(db.IsOpen());
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    EXPECT_TRUE(db.OpenDatabase(path.c_str()));
}

TEST_F(DiskManagerTest, InvalidPathAndStateErrors) {
    EXPECT_FALSE(db.CreateDatabase(nullptr));
    EXPECT_EQ(EINVAL, errno);
    EXPECT_FALSE(db.OpenDatabase(""));
    EXPECT_EQ(EINVAL, errno);
    EXPECT_FALSE(db.CreateDatabase((path + "/missing").c_str()));
    EXPECT_EQ(ENOENT, errno);
    EXPECT_FALSE(db.Sync());
    EXPECT_EQ(EBADF, errno);
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    EXPECT_FALSE(db.CreateDatabase(path.c_str()));
    EXPECT_EQ(EBUSY, errno);
    EXPECT_FALSE(db.WritePage(0, nullptr));
    EXPECT_EQ(EINVAL, errno);
    EXPECT_TRUE(db.WritePage(0, page.data()));
}

TEST_F(DiskManagerTest, DuplicateCreatePreservesData) {
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    page.fill('q');
    ASSERT_TRUE(db.WritePage(0, page.data()));
    ASSERT_TRUE(db.CloseDatabase());
    EXPECT_FALSE(db.CreateDatabase(path.c_str()));
    EXPECT_EQ(EEXIST, errno);
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    decltype(page) actual{};
    ASSERT_TRUE(db.ReadPage(0, actual.data()));
    EXPECT_EQ(page, actual);
}

TEST_F(DiskManagerTest, TruncateDuringUseAndRecover) {
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    ASSERT_TRUE(db.WritePage(0, page.data()));
    ASSERT_EQ(0, truncate(path.c_str(), PAGE_SIZE - 1));
    page.fill('z');
    auto before = page;
    EXPECT_FALSE(db.ReadPage(0, page.data()));
    EXPECT_EQ(EIO, errno);
    EXPECT_EQ(before, page);
    ASSERT_TRUE(db.WritePage(0, before.data()));
    EXPECT_FALSE(db.ReadPage(UINT32_MAX, page.data()));
    EXPECT_EQ(ENODATA, errno);
    EXPECT_EQ(before, page);
    EXPECT_TRUE(db.ReadPage(0, page.data()));
}

TEST_F(DiskManagerTest, InvalidRangesDoNotExtendFile) {
    File file;
    ASSERT_EQ(0, file.CreateFile(path.c_str()));
    ASSERT_EQ(0, file.OpenFile(path.c_str()));
    EXPECT_EQ(-1, file.WriteAt(page.data(), 1, -1));
    EXPECT_EQ(-1, file.ReadAt(page.data(), SIZE_MAX, 0));
    EXPECT_EQ(-1, file.WriteAt(page.data(), 2, std::numeric_limits<off_t>::max()));
    EXPECT_EQ(-1, file.WriteAt(nullptr, 1, 0));
    EXPECT_EQ(-1, file.Read(page.data(), -1));
    EXPECT_EQ(-1, file.Write(page.data(), 0));
    EXPECT_EQ(0, file.GetFileSize());
}

TEST_F(DiskManagerTest, PositionedTransfersKeepSequentialCursor) {
    File file;
    ASSERT_EQ(0, file.CreateFile(path.c_str()));
    ASSERT_EQ(0, file.OpenFile(path.c_str()));
    ASSERT_EQ(4, file.WriteAt("a\0bc", 4, 0));
    ASSERT_EQ(1, file.Read(page.data(), 1));
    EXPECT_EQ('a', page[0]);
    ASSERT_EQ(2, file.ReadAt(page.data(), 2, 2));
    EXPECT_EQ("bc", std::string(page.data(), 2));
    ASSERT_EQ(3, file.Read(page.data(), 3));
    EXPECT_EQ(std::string("\0bc", 3), std::string(page.data(), 3));
}

TEST_F(DiskManagerTest, RandomOverwriteAndReopen) {
    std::mt19937 rng(20261214);
    std::array<decltype(page), 32> expected{};
    ASSERT_TRUE(db.CreateDatabase(path.c_str()));
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    for (int i = 0; i < 512; ++i) {
        auto id = rng() % expected.size();
        auto& data = expected[id];
        for (auto& c : data) c = static_cast<char>(rng() & 255);
        ASSERT_TRUE(db.WritePage(id, data.data()));
        ASSERT_TRUE(db.ReadPage(id, page.data()));
        ASSERT_EQ(data, page);
    }
    ASSERT_TRUE(db.Sync());
    ASSERT_TRUE(db.CloseDatabase());
    ASSERT_TRUE(db.OpenDatabase(path.c_str()));
    for (unsigned i = 0; i < expected.size(); ++i) {
        ASSERT_TRUE(db.ReadPage(i, page.data()));
        ASSERT_EQ(expected[i], page);
    }
}

TEST_F(DiskManagerTest, ShortReadsFail) {
    File file;
    ASSERT_EQ(0, file.CreateFile(path.c_str()));
    ASSERT_EQ(0, file.OpenFile(path.c_str()));
    ASSERT_EQ(3, file.WriteAt("abc", 3, 0));
    EXPECT_EQ(-1, file.ReadAt(page.data(), 4, 0));
    EXPECT_EQ(EIO, errno);
    EXPECT_EQ(-1, file.Read(page.data(), 4));
    EXPECT_EQ(EIO, errno);
    EXPECT_EQ(-1, file.Read(page.data(), 1));
    EXPECT_EQ(ENODATA, errno);
}

// 只限制测试子进程的文件大小，强制系统调用返回部分写入。
TEST_F(DiskManagerTest, ShortWritesFailImmediately) {
    File file;
    ASSERT_EQ(0, file.CreateFile(path.c_str()));
    ASSERT_EQ(0, file.OpenFile(path.c_str()));
    ASSERT_EXIT({
        signal(SIGXFSZ, SIG_IGN);
        struct rlimit limit;
        if (getrlimit(RLIMIT_FSIZE, &limit)) _exit(1);
        limit.rlim_cur = 3;
        if (setrlimit(RLIMIT_FSIZE, &limit)) _exit(2);
        if (file.Write("abcd", 4) != -1 || errno != EIO) _exit(3);
        if (file.GetFileSize() != 3) _exit(4);
        if (file.WriteAt("abcd", 4, 0) != -1 || errno != EIO) _exit(5);
        _exit(0);
    }, ::testing::ExitedWithCode(0), "");
}
