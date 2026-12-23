// common/path_util.cpp is gpu/files.blood now.
#include "port_gpu.h"
#include <array>
#include "common/types.h"
#include "common/path_util.h"
namespace Common::FS {
BLOOD(const wchar_t *, gpu_user_path, (u64 which))
const std::filesystem::path &GetUserPath(PathType which) {
    static const auto paths = [] {
        std::array<std::filesystem::path, size_t(PathType::CustomModulesDir) + 1> all;
        for (size_t i = 0; i < all.size(); ++i) all[i] = gpu_user_path(i);
        return all;
    }();
    return paths[size_t(which)];
}
std::string GetUserPathString(PathType which) {
    const auto text = GetUserPath(which).u8string();
    return {text.begin(), text.end()};
}
} // namespace Common::FS
