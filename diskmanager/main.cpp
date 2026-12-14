#include <cstdint>
#include "Page.h"
#include "SlotPage.h"

#include <gtest/gtest.h>
#include <cstring>
#include <limits>
#include <string>

namespace {

// 每个测试使用独立页面，避免测试执行顺序影响结果。
class SlotPageTest : public ::testing::Test {
protected:
    char buffer[PAGE_SIZE] = {};
    Page page{buffer};
    SlotPage slots;

    void SetUp() override {
        page.Init(0, PAGE_TYPE_SLOT);
        ASSERT_EQ(0, slots.Init(&page));
        ASSERT_EQ(0, slots.InsertData("name", 4, "qixianghui", 10));
        ASSERT_EQ(1, slots.InsertData("age", 3, "19", 2));
        ASSERT_EQ(2, slots.InsertData("school", 6, "linzi", 5));
    }

    void ExpectRecord(uint32_t id, const std::string &expected_key,
                      const std::string &expected_value) {
        char key[PAGE_SIZE] = {};
        char value[PAGE_SIZE] = {};
        uint32_t key_size = 0, value_size = 0;
        ASSERT_EQ(0, slots.ReadData(id, key, key_size, value, value_size));
        EXPECT_EQ(expected_key, std::string(key, key_size));
        EXPECT_EQ(expected_value, std::string(value, value_size));
    }

    void ExpectValue(const char *key, uint32_t key_size, int id,
                     const std::string &expected) {
        char value[PAGE_SIZE] = {};
        uint32_t value_size = 0;
        ASSERT_EQ(id, slots.FindKey(key, key_size, value, value_size));
        EXPECT_EQ(expected, std::string(value, value_size));
    }
};

TEST_F(SlotPageTest, ReadsInsertedRecords) {
    // 原示例的 name 长度为 10，包含字符串末尾的 '\0'。
    ExpectRecord(0, "name", std::string("qixianghui", 10));
    ExpectRecord(1, "age", "19");
    ExpectRecord(2, "school", "linzi");
}

TEST_F(SlotPageTest, FindsExactKeys) {
    ExpectValue("school", 6, 2, "linzi");
    ExpectValue("age", 3, 1, "19");
    char value[PAGE_SIZE];
    uint32_t size = 0;
    EXPECT_EQ(-1, slots.FindKey("ag", 2, value, size));
    EXPECT_EQ(-1, slots.FindKey("ages", 4, value, size));
    EXPECT_EQ(-1, slots.FindKey("missing", 7, value, size));
}

TEST_F(SlotPageTest, DeletesOnlyRequestedRecord) {
    ASSERT_EQ(0, slots.DeleteRecord(0));
    EXPECT_EQ(-1, slots.DeleteRecord(0));
    char key[PAGE_SIZE], value[PAGE_SIZE];
    uint32_t key_size = 0, value_size = 0;
    EXPECT_EQ(-1, slots.ReadData(0, key, key_size, value, value_size));
    EXPECT_EQ(-1, slots.FindKey("name", 4, value, value_size));
    ExpectRecord(1, "age", "19");
    ExpectRecord(2, "school", "linzi");
}

TEST_F(SlotPageTest, CompactsAndPreservesSlotIds) {
    slot_t removed;
    ASSERT_EQ(0, slots.GetSlot(0, &removed));
    ASSERT_EQ(0, slots.DeleteRecord(0));
    const auto free_before = page.GetFreeSpace();
    ASSERT_EQ(0, slots.Compact());
    EXPECT_EQ(free_before + removed.length, page.GetFreeSpace());
    ExpectRecord(1, "age", "19");
    ExpectRecord(2, "school", "linzi");
    ASSERT_EQ(0, slots.GetSlot(0, &removed));
    EXPECT_EQ(static_cast<uint32_t>(SLOT_INVALID), removed.status);
    EXPECT_EQ(0u, removed.length);
    const auto free_after = page.GetFreeSpace();
    ASSERT_EQ(0, slots.Compact());
    EXPECT_EQ(free_after, page.GetFreeSpace());
}

TEST_F(SlotPageTest, UpdatesAfterCompaction) {
    ASSERT_EQ(0, slots.DeleteRecord(0));
    ASSERT_EQ(0, slots.Compact());
    ASSERT_EQ(2, slots.UpdateRecord("school", 6, "linziqu123", 10));
    ExpectValue("school", 6, 2, std::string("linziqu123", 10));
    ASSERT_EQ(1, slots.UpdateRecord("age", 3, "190", 3));
    ExpectValue("age", 3, 1, "190");
}

TEST_F(SlotPageTest, ShrinksRecordAndReclaimsSpace) {
    ASSERT_EQ(2, slots.UpdateRecord("school", 6, "x", 1));
    ExpectRecord(2, "school", "x");
    const auto free_before = page.GetFreeSpace();
    ASSERT_EQ(0, slots.Compact());
    EXPECT_EQ(free_before + 4, page.GetFreeSpace());
    ExpectRecord(2, "school", "x");
}

TEST_F(SlotPageTest, RejectsInvalidInputWithoutChangingRecords) {
    EXPECT_EQ(-1, slots.InsertData(nullptr, 1, "x", 1));
    EXPECT_EQ(-1, slots.InsertData("x", std::numeric_limits<uint32_t>::max(), "y", 1));
    EXPECT_EQ(-1, slots.UpdateRecord("ag", 2, "x", 1));
    EXPECT_EQ(-1, slots.UpdateRecord("age", 3, "x", PAGE_SIZE));
    EXPECT_EQ(-1, slots.DeleteRecord(99));
    ExpectRecord(1, "age", "19");
}

TEST_F(SlotPageTest, FullPageRejectsInsertWithoutMutation) {
    while (slots.InsertData("k", 1, "v", 1) >= 0) {}
    char snapshot[PAGE_SIZE];
    std::memcpy(snapshot, buffer, PAGE_SIZE);
    EXPECT_EQ(-1, slots.InsertData("k", 1, "v", 1));
    EXPECT_EQ(0, std::memcmp(snapshot, buffer, PAGE_SIZE));
    ExpectRecord(1, "age", "19");
}

TEST(PageTest, InitializesAndChecksByteBoundaries) {
    char buffer[PAGE_SIZE];
    Page page(buffer);
    page.Init(7, PAGE_TYPE_SLOT);
    EXPECT_TRUE(page.IsValid());
    EXPECT_EQ(7u, page.GetPageId());
    EXPECT_EQ(PAGE_TYPE_SLOT, page.GetPageType());
    EXPECT_EQ(static_cast<unsigned>(PAGE_DATA_SIZE), page.GetFreeSpace());
    char value = 0;
    EXPECT_EQ(-1, page.WriteBytes("x", -1, 1));
    EXPECT_EQ(-1, page.ReadBytes(&value, -1, 1));
    EXPECT_EQ(-1, page.WriteBytes("x", PAGE_SIZE, 1));
    ASSERT_EQ(0, page.WriteBytes("x", PAGE_SIZE - 1, 1));
    ASSERT_EQ(0, page.ReadBytes(&value, PAGE_SIZE - 1, 1));
    EXPECT_EQ('x', value);
    page.Reset();
    EXPECT_FALSE(page.IsValid());
}

} // namespace
