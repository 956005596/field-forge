#ifndef FF_PLATFORM_H
#define FF_PLATFORM_H
#include <stdio.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// CLI arguments and JSON paths use UTF-8 on every platform.
#ifdef _WIN32
FILE* ff_temp_stream(void);
long ff_processor_count(void);
#endif
FILE* ff_open(const char* path, const char* mode);
int ff_mkdirs(const char* path);
int64_t ff_file_size(const char* path);
int ff_exe_dir(char* buffer, size_t capacity);
double ff_monotonic_seconds(void);

#ifdef __cplusplus
}
#endif
#endif
