#ifndef FILE_H_
#define FILE_H_

#include <stdio.h>
#include <sys/types.h>

class File {
public:
    File();
    ~File();
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    bool IsRegular() const;
    bool IsOpen() const { return m_fd >= 0; }
    int CreateFile(const char *filename);
    int OpenFile(const char *filename);
    // 仅完整传输返回字节数。短读、短写返回 -1，不补读补写，已传输的数据不会回滚。
    long Read(char *buf, const int size);
    long Write(const char *buf, const int size);
    long ReadAt(char *buf, const size_t size, const off_t offset);
    long WriteAt(const char *buf, const size_t size, const off_t offset);
    long GetFileSize();
    int Access(const char *filename);
    int Sync();
    int Close();
private:
    int m_fd;
};
#endif
