#pragma once
#include <cstddef>
using esp_err_t = int;
constexpr int ESP_OK = 0;
enum esp_partition_subtype_t { host_scratch = 0x40 };
constexpr int ESP_PARTITION_TYPE_DATA = 1;
struct esp_partition_t { size_t size; };
const esp_partition_t* esp_partition_find_first(int,esp_partition_subtype_t,const char*);
int esp_partition_read(const esp_partition_t*, size_t, void*, size_t);
int esp_partition_write(const esp_partition_t*, size_t, const void*, size_t);
int esp_partition_erase_range(const esp_partition_t*, size_t, size_t);
