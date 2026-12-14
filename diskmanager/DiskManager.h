#pragma once

#include "File.h"
#include "Page.h"

// 单文件页管理器。调用方负责并发控制及缓冲区生命周期。
// 返回 false 时可立即读取 errno。读到页末无数据为 ENODATA，残缺页为 EIO。
// 写失败时文件可能已部分修改，调用方不能假定整页写入具有原子性。
class DiskManager {
public:
    // 独占创建空文件，不自动打开，不覆盖已有数据库。
    bool CreateDatabase(const char* filename);
    bool OpenDatabase(const char* filename);
    bool IsOpen() const { return m_file.IsOpen(); }
    bool CloseDatabase();
    bool Sync();

    // 页号从 0 开始，buffer 至少有 PAGE_SIZE 字节。
    // 读失败保留原缓冲区。写成功后需要显式 Sync 确认持久化。
    bool ReadPage(uint32_t page_id, char* buffer);
    bool WritePage(uint32_t page_id, const char* buffer);
    static bool PageidToOffset(uint32_t page_id, long* offset);

private:
    File m_file;
};
