#include "File.h"
#include <cerrno>
#include <fcntl.h>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>

namespace {
int Fail(int error) {
    errno = error;
    return -1;
}

int OpenPath(const char* path, int flags) {
    if (!path || !*path) return Fail(EINVAL);
    int fd;
    do {
        fd = open(path, flags | O_CLOEXEC, 0644);
    } while (fd < 0 && errno == EINTR);
    return fd;
}

bool ValidRange(off_t offset, size_t size) {
    return offset >= 0 && size > 0 && size <= std::numeric_limits<ssize_t>::max() &&
           size - 1 <= static_cast<unsigned long long>(std::numeric_limits<off_t>::max() - offset);
}
}

File::File() : m_fd(-1) {}

File::~File() {
    if (IsOpen()) Close();
}

int File::CreateFile(const char* filename) {
    int fd = OpenPath(filename, O_RDWR | O_CREAT | O_EXCL);
    return fd < 0 ? -1 : close(fd);
}

int File::OpenFile(const char* filename) {
    if (IsOpen()) return Fail(EBUSY);
    m_fd = OpenPath(filename, O_RDWR);
    return IsOpen() ? 0 : -1;
}

bool File::IsRegular() const {
    struct stat st;
    if (fstat(m_fd, &st) != 0) return false;
    if (S_ISREG(st.st_mode)) return true;
    errno = EINVAL;
    return false;
}

int File::Access(const char* filename) {
    return filename && *filename ? access(filename, F_OK) : Fail(EINVAL);
}

long File::Read(char* buf, int size) {
    if (!IsOpen()) return Fail(EBADF);
    if (!buf || size <= 0) return Fail(EINVAL);
    ssize_t n;
    do {
        n = read(m_fd, buf, size);
    } while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    if (n == 0) return Fail(ENODATA);
    return static_cast<size_t>(n) == static_cast<size_t>(size) ? n : Fail(EIO);
}

long File::Write(const char* buf, int size) {
    if (!IsOpen()) return Fail(EBADF);
    if (!buf || size <= 0) return Fail(EINVAL);
    ssize_t n;
    do {
        n = write(m_fd, buf, size);
    } while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    return static_cast<size_t>(n) == static_cast<size_t>(size) ? n : Fail(EIO);
}

long File::ReadAt(char* buf, size_t size, off_t offset) {
    if (!IsOpen()) return Fail(EBADF);
    if (!buf || !ValidRange(offset, size)) return Fail(EINVAL);
    ssize_t n;
    do {
        n = pread(m_fd, buf, size, offset);
    } while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    if (n == 0) return Fail(ENODATA);
    return static_cast<size_t>(n) == static_cast<size_t>(size) ? n : Fail(EIO);
}

long File::WriteAt(const char* buf, size_t size, off_t offset) {
    if (!IsOpen()) return Fail(EBADF);
    if (!buf || !ValidRange(offset, size)) return Fail(EINVAL);
    ssize_t n;
    do {
        n = pwrite(m_fd, buf, size, offset);
    } while (n < 0 && errno == EINTR);
    if (n < 0) return -1;
    return static_cast<size_t>(n) == static_cast<size_t>(size) ? n : Fail(EIO);
}

long File::GetFileSize() {
    struct stat st;
    if (!IsOpen()) return Fail(EBADF);
    if (fstat(m_fd, &st) != 0) return -1;
    return st.st_size;
}

int File::Sync() {
    if (!IsOpen()) return Fail(EBADF);
    int result;
    do {
        result = fsync(m_fd);
    } while (result < 0 && errno == EINTR);
    return result;
}

int File::Close() {
    if (!IsOpen()) return Fail(EBADF);
    int fd = m_fd;
    m_fd = -1;
    return close(fd);
}
