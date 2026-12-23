// common/io_file.cpp and error.cpp are gpu/files.blood now. What nobody calls is not here.
#include "port_gpu.h"
#include "common/io_file.h"
namespace Common::FS {
BLOOD(std::FILE *, gpu_stream_open, (const wchar_t *path, u32 mode, u32 text, u32 share, int *result))
BLOOD(void, gpu_stream_close, (std::FILE *file, const wchar_t *path))
BLOOD(u64, gpu_stream_size, (std::FILE *file, const wchar_t *path))
IOFile::IOFile(const std::filesystem::path &path, FileAccessMode mode, FileType type, FileShareFlag flag) { Open(path, mode, type, flag); }
IOFile::~IOFile() { Close(); }
int IOFile::Open(const std::filesystem::path &path, FileAccessMode mode, FileType type, FileShareFlag flag) {
    Close();
    file_path = path; file_access_mode = mode; file_type = type;
    int result = 0;
    file = gpu_stream_open(file_path.c_str(), u32(mode), type == FileType::TextFile, u32(flag), &result);
    return result;
}
void IOFile::Close() { if (file) gpu_stream_close(file, file_path.c_str()); file = nullptr; }
u64 IOFile::GetSize() const { return file ? gpu_stream_size(file, file_path.c_str()) : 0; }
} // namespace Common::FS
