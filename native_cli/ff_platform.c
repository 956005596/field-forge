#include "ff_platform.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <wchar.h>

static wchar_t* wide_path(const char* path) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!n) { errno = EINVAL; return NULL; }
    wchar_t* result = malloc((size_t)n * sizeof(*result));
    if (!result) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, result, n)) {
        free(result);
        errno = EINVAL;
        return NULL;
    }
    return result;
}

long ff_processor_count(void) {
    return (long)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
}

FILE* ff_temp_stream(void) {
    wchar_t dir[MAX_PATH], name[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, dir);
    if (!n || n >= MAX_PATH || !GetTempFileNameW(dir, L"ff", 0, name)) return NULL;
    FILE* stream = _wfopen(name, L"w+bD");
    if (!stream) DeleteFileW(name);
    return stream;
}

FILE* ff_open(const char* path, const char* mode) {
    wchar_t* wpath = wide_path(path);
    if (!wpath) return NULL;
    FILE* f = _wfopen(wpath, mode[0] == 'r' ? L"rb" : L"wb");
    free(wpath);
    return f;
}

int64_t ff_file_size(const char* path) {
    wchar_t* p = wide_path(path);
    if (!p) return -1;
    struct _stat64 st;
    int rc = _wstat64(p, &st);
    free(p);
    return rc == 0 && (st.st_mode & _S_IFMT) == _S_IFREG ? st.st_size : -1;
}

static int mkdir_one(const char* path) {
    wchar_t* p = wide_path(path);
    if (!p) return -1;
    int rc = _wmkdir(p);
    if (rc != 0 && errno == EEXIST) {
        struct _stat64 st;
        if (_wstat64(p,&st) == 0) {
            if ((st.st_mode & _S_IFMT) == _S_IFDIR) rc = 0;
            else errno = ENOTDIR;
        }
    }
    free(p);
    return rc;
}

int ff_exe_dir(char* buffer, size_t capacity) {
    wchar_t path[32768];
    DWORD len = GetModuleFileNameW(NULL, path, 32768);
    if (!len || len >= 32768) return -1;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return -1;
    *slash = 0;
    return WideCharToMultiByte(CP_UTF8, 0, path, -1, buffer, (int)capacity, NULL, NULL) ? 0 : -1;
}

double ff_monotonic_seconds(void) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return (double)now.QuadPart / (double)frequency.QuadPart;
}

extern int ff_main(int argc, char** argv);
int wmain(int argc, wchar_t** args) {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_CHAR) SetConsoleOutputCP(CP_UTF8);
    char** argv = calloc((size_t)argc + 1, sizeof(*argv));
    if (!argv) return 1;
    int result = 1;
    for (int i = 0; i < argc; ++i) {
        int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, args[i], -1, NULL, 0, NULL, NULL);
        if (!n || !(argv[i] = malloc((size_t)n))) goto cleanup;
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, args[i], -1, argv[i], n, NULL, NULL)) goto cleanup;
    }
    result = ff_main(argc, argv);
cleanup:
    for (int i = 0; i < argc; ++i) free(argv[i]);
    free(argv);
    return result;
}
#else
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

FILE* ff_open(const char* path, const char* mode) { return fopen(path, mode); }
int64_t ff_file_size(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode) ? st.st_size : -1;
}

static int mkdir_one(const char* path) {
    if (mkdir(path,0755) == 0) return 0;
    struct stat st;
    if (errno != EEXIST || stat(path,&st) != 0) return -1;
    if (S_ISDIR(st.st_mode)) return 0;
    errno = ENOTDIR;
    return -1;
}

int ff_exe_dir(char* buffer, size_t capacity) {
#ifdef __APPLE__
    char raw[4096];
    uint32_t n = sizeof(raw);
    if (_NSGetExecutablePath(raw,&n) != 0) return -1;
    char* resolved = realpath(raw,NULL);
    if (!resolved) return -1;
    int written = snprintf(buffer,capacity,"%s",resolved);
    free(resolved);
    if (written < 0 || (size_t)written >= capacity) return -1;
#else
    ssize_t n = readlink("/proc/self/exe",buffer,capacity);
    if (n < 0 || (size_t)n >= capacity) return -1;
    buffer[n] = 0;
#endif
    char* slash = strrchr(buffer,'/');
    if (!slash) return -1;
    *slash = 0;
    return 0;
}
double ff_monotonic_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
#endif

int ff_mkdirs(const char* path) {
    if (!*path) { errno = EINVAL; return -1; }
    size_t len = strlen(path);
    char* tmp = malloc(len+1);
    if (!tmp) return -1;
    memcpy(tmp,path,len+1);
    size_t start = 1;
#ifdef _WIN32
    for (size_t i = 0; i < len; ++i) if (tmp[i] == '\\') tmp[i] = '/';
    if (len >= 2 && tmp[1] == ':') start = 2;
    if (tmp[0] == '/' && tmp[1] == '/') {
        // A UNC server and share are roots, not creatable directory components.
        char* server = strchr(tmp+2,'/');
        char* share = server ? strchr(server+1,'/') : NULL;
        start = share ? (size_t)(share-tmp) : len;
    }
#endif
    int rc = 0;
    for (size_t i = start; i <= len; ++i) {
        if (tmp[i] != '/' && tmp[i] != 0) continue;
        if (tmp[i-1] == '/' || tmp[i-1] == ':') continue;
        char end = tmp[i];
        tmp[i] = 0;
        if (mkdir_one(tmp) != 0) { rc = -1; break; }
        tmp[i] = end;
    }
    free(tmp);
    return rc;
}
