#include "DiskManager.h"
#include <cstring>
#include <cerrno>
#include <limits>

namespace {
bool Fail(int error) {
    errno = error;
    return false;
}
}

bool DiskManager::CreateDatabase(const char* filename) {
    if (IsOpen()) return Fail(EBUSY);
    return m_file.CreateFile(filename) == 0;
}

bool DiskManager::OpenDatabase(const char* filename) {
    if (m_file.OpenFile(filename) != 0) return false;
    if (m_file.IsRegular()) return true;
    const int error = errno;
    m_file.Close();
    return Fail(error);
}

bool DiskManager::CloseDatabase() {
    return m_file.Close() == 0;
}

bool DiskManager::Sync() {
    return m_file.Sync() == 0;
}

bool DiskManager::PageidToOffset(uint32_t page_id, long* offset) {
    constexpr uint64_t maxOffset = std::numeric_limits<long>::max();
    const uint64_t start = static_cast<uint64_t>(page_id) * PAGE_SIZE;
    if (!offset) return Fail(EINVAL);
    if (start > maxOffset - (PAGE_SIZE - 1)) return Fail(EOVERFLOW);
    *offset = static_cast<long>(start);
    return true;
}

bool DiskManager::ReadPage(uint32_t page_id, char* buffer) {
    long offset;
    if (!buffer) return Fail(EINVAL);
    if (!PageidToOffset(page_id, &offset)) return false;
    char page[PAGE_SIZE];
    if (m_file.ReadAt(page, PAGE_SIZE, offset) != PAGE_SIZE) return false;
    std::memcpy(buffer, page, PAGE_SIZE);
    return true;
}

bool DiskManager::WritePage(uint32_t page_id, const char* buffer) {
    long offset;
    if (!buffer) return Fail(EINVAL);
    if (!PageidToOffset(page_id, &offset)) return false;
    return m_file.WriteAt(buffer, PAGE_SIZE, offset) == PAGE_SIZE;
}
