// common/string_util.cpp: only this is still called from C++ (gpu/files.blood).
#include "port_gpu.h"
#include "common/types.h"
#include "common/string_util.h"
namespace Common {
BLOOD(void, gpu_text_lower, (char *text, u64 length))
std::string ToLower(std::string_view text) { std::string out{text}; gpu_text_lower(out.data(), out.size()); return out; }
} // namespace Common
