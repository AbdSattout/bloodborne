// The original's libSceAvPlayer for gpu_tests/video.blood: its functions as the game finds them, and the copy of a
// picture.
#include <cstring>
#include "core/libraries/libs.h"
#include "core/libraries/videodec/video_utils.h"
extern "C" {
#include <libavutil/frame.h>
uintptr_t bbgpu_resolve(const char *nid);
void runtime_file_configure(const char *app0, const char *user);
int runtime_file_translate(const char *guest, char *out, size_t size);
void runtime_thread_attach_host(const char *name);
}
namespace Libraries::AvPlayer { void RegisterLib(Core::Loader::SymbolsResolver *); }
#define REF extern "C" __declspec(dllexport)

REF uintptr_t ref_video_function(const char *nid) {
    static Core::Loader::SymbolsResolver resolver;
    static const bool registered = (Libraries::AvPlayer::RegisterLib(&resolver), true);
    return registered ? bbgpu_resolve(nid) : 0;
}
REF void ref_video_copy(u8 *to, u64 room, const AVFrame *from) { Libraries::Videodec::CopyNV12Data(to, room, *from); }
REF void ref_video_files(const char *app0, const char *user) { runtime_file_configure(app0, user); }
REF int ref_video_translate(const char *guest, char *out, size_t room) { return runtime_file_translate(guest, out, room); }
REF void ref_video_attach(const char *name) { runtime_thread_attach_host(name); }
// The first byte that differs in `n` bytes, or `n`.
REF u64 ref_video_differ(const u8 *a, const u8 *b, u64 n) {
    if (!std::memcmp(a, b, n)) return n;
    u64 i = 0;
    while (a[i] == b[i]) ++i;
    return i;
}
