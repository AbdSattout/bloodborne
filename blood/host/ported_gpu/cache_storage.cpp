// video_core/cache_storage.cpp is gpu/cache_storage.blood now. C++'s vectors and the path stay here.
#include "port_gpu.h"
#include "common/elf_info.h"
#include "video_core/cache_storage.h"
namespace Storage {
BLOOD(void, gpu_cache_open, (const char *serial, u64 length))
BLOOD(void, gpu_cache_close, ())
BLOOD(void, gpu_cache_clear, ())
BLOOD(u32, gpu_cache_save, (u32 kind, const char *name, u64 length, const void *data, u64 bytes))
BLOOD(u64, gpu_cache_find, (u32 kind, const char *name, u64 length, u64 *bytes))
BLOOD(u32, gpu_cache_take, (u32 kind, u64 file, void *to, u64 bytes))
BLOOD(u64, gpu_cache_each, (u32 kind))
BLOOD(u64, gpu_cache_next, (u64 each, u64 *bytes))
BLOOD(void, gpu_cache_each_end, (u64 each))
BLOOD(const wchar_t *, gpu_cache_driver, ())
void DataBase::Open() {
    if (opened) return;
    const auto serial = Common::ElfInfo::Instance().GameSerial();
    gpu_cache_open(serial.data(), serial.size());
    opened = true;
}
void DataBase::Close() { if (opened) { opened = false; gpu_cache_close(); } }
void DataBase::Clear() { if (opened) gpu_cache_clear(); }
void DataBase::FinishPreload() {}
bool DataBase::Save(BlobType type, const std::string &name, std::vector<u8> &&data) {
    return opened && gpu_cache_save(u32(type), name.data(), name.size(), data.data(), data.size());
}
bool DataBase::Save(BlobType type, const std::string &name, std::vector<u32> &&data) {
    return opened && gpu_cache_save(u32(type), name.data(), name.size(), data.data(), data.size() * 4);
}
template <typename T> static bool Take(BlobType type, u64 file, u64 bytes, std::vector<T> &data) {
    data.resize(bytes / sizeof(T));
    if (gpu_cache_take(u32(type), file, data.data(), data.size() * sizeof(T))) return true;
    data.clear();
    return false;
}
template <typename T> static void LoadInto(BlobType type, const std::string &name, std::vector<T> &data) {
    u64 bytes = 0;
    if (const u64 file = gpu_cache_find(u32(type), name.data(), name.size(), &bytes)) Take(type, file, bytes, data);
}
void DataBase::Load(BlobType type, const std::string &name, std::vector<u8> &data) { if (opened) LoadInto(type, name, data); }
void DataBase::Load(BlobType type, const std::string &name, std::vector<u32> &data) { if (opened) LoadInto(type, name, data); }
void DataBase::ForEachBlob(BlobType type, const std::function<void(std::vector<u8> &&data)> &func) {
    struct Each { u64 at; ~Each() { gpu_cache_each_end(at); } } each{gpu_cache_each(u32(type))};
    u64 bytes = 0;
    while (const u64 file = gpu_cache_next(each.at, &bytes)) {
        std::vector<u8> data;
        if (Take(type, file, bytes, data)) func(std::move(data));
    }
}
std::filesystem::path DataBase::DriverCachePath() const { const wchar_t *path = gpu_cache_driver(); return path ? path : L"driver.vkcache"; }
} // namespace Storage
