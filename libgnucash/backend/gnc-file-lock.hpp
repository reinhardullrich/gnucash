// SPDX-License-Identifier: GPL-2.0-or-later
// Local book locks shared by file-format conversions.
#pragma once
#include <glib/gstdio.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#ifdef G_OS_WIN32
#include <windows.h>
#include <io.h>
#else
#include <sys/file.h>
#endif

namespace
{
inline int open_xml_lock(const std::string& path, bool create = false)
{
#ifdef G_OS_WIN32
    auto name = g_utf8_to_utf16(path.c_str(), -1, nullptr, nullptr, nullptr);
    if (!name) { errno = EINVAL; return -1; }
    auto handle = CreateFileW(reinterpret_cast<LPCWSTR>(name), GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, create ? CREATE_NEW : OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    auto error = GetLastError();
    g_free(name);
    if (handle == INVALID_HANDLE_VALUE)
    {
        errno = error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS ? EEXIST : EACCES;
        return -1;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) || info.nNumberOfLinks != 1 ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
    {
        CloseHandle(handle);
        errno = EACCES;
        return -1;
    }
    auto fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), O_RDWR | O_BINARY);
    if (fd < 0) CloseHandle(handle);
    return fd;
#else
    int fd = g_open(path.c_str(), O_RDWR | O_NOFOLLOW | O_NONBLOCK |
                    (create ? O_CREAT | O_EXCL : 0), 0600);
    if (fd >= 0)
    {
        struct stat info{};
        if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_nlink != 1)
        {
            close(fd);
            errno = EACCES;
            return -1;
        }
    }
    return fd;
#endif
}

// A takeover and a save must not race between checking ownership and renaming
// the book. Hold this advisory lock just for the operation, never while editing.
class XmlLockGuard
{
public:
    explicit XmlLockGuard(int fd) : m_fd(fd)
    {
        if (fd < 0) return;
#ifdef G_OS_WIN32
        m_region.Offset = 4096; // Outside the ownership token.
        locked = LockFileEx(handle(), LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                            0, 1, 0, &m_region);
#else
        locked = flock(fd, LOCK_EX | LOCK_NB) == 0;
#endif
    }
    ~XmlLockGuard()
    {
        if (m_fd < 0) return;
        if (locked)
        {
#ifdef G_OS_WIN32
            UnlockFileEx(handle(), 0, 1, 0, &m_region);
#else
            flock(m_fd, LOCK_UN);
#endif
        }
        close(m_fd);
    }
    bool locked{false};
private:
    int m_fd;
#ifdef G_OS_WIN32
    OVERLAPPED m_region{};
    HANDLE handle() const { return reinterpret_cast<HANDLE>(_get_osfhandle(m_fd)); }
#endif
};
}
inline bool
has_sqlite_header(const char* path)
{
    char header[16]{};
    auto file = g_fopen(path, "rb");
    if (!file) return false;
    auto count = fread(header, 1, sizeof(header), file);
    fclose(file);
    return count == sizeof(header) && memcmp(header, "SQLite format 3", sizeof(header)) == 0;
}
