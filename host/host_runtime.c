/* Simulator runtime services. SPDX-License-Identifier: MIT */
#include "host_runtime.h"

#include <stdint.h>
#include <stdio.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

static uint64_t filetime(FILETIME value)
{
    return (uint64_t)value.dwLowDateTime | ((uint64_t)value.dwHighDateTime << 32);
}

double host_wall_ms(void)
{
    LARGE_INTEGER count;
    static LARGE_INTEGER frequency;
    if (frequency.QuadPart == 0) QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&count);
    return (double)count.QuadPart * 1000.0 / (double)frequency.QuadPart;
}

double host_cpu_ms(void)
{
    FILETIME created, ended, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user)) return 0;
    return (double)(filetime(kernel) + filetime(user)) / 10000.0;
}

size_t host_peak_working_set_bytes(void)
{
    PROCESS_MEMORY_COUNTERS memory = {0};
    memory.cb = sizeof(memory);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) return 0;
    return (size_t)memory.PeakWorkingSetSize;
}

bool host_replace_file(const char *source, const char *destination)
{
    return MoveFileExA(source, destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool host_ensure_directory(const char *path)
{
    if (CreateDirectoryA(path, NULL)) return true;
    if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

#else
#include <errno.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>

static double clock_ms(clockid_t id)
{
    struct timespec stamp;
    if (clock_gettime(id, &stamp) != 0) return 0;
    return (double)stamp.tv_sec * 1000.0 + (double)stamp.tv_nsec / 1000000.0;
}

double host_wall_ms(void)
{
    return clock_ms(CLOCK_MONOTONIC);
}

double host_cpu_ms(void)
{
    return clock_ms(CLOCK_PROCESS_CPUTIME_ID);
}

size_t host_peak_working_set_bytes(void)
{
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
    return (size_t)usage.ru_maxrss * 1024u;
}

bool host_replace_file(const char *source, const char *destination)
{
    return rename(source, destination) == 0;
}

bool host_ensure_directory(const char *path)
{
    if (mkdir(path, 0700) == 0) return true;
    if (errno != EEXIST) return false;
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}
#endif
