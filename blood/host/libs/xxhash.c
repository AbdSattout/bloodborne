/* XXH3_128bits returns a 128-bit structure in registers on SysV. Give Blood an explicit output
 * parameter instead of reusing the Windows return convention. libxxhash is loaded at run time so
 * cross builds need no xxHash development package. */
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint64_t low64;
    uint64_t high64;
} BB_XXH128;

typedef BB_XXH128 (*BB_XXH128Fn)(const void *, size_t, uint64_t);

int bb_gpu_xxh3_128(void *out, const void *at, size_t bytes) {
    static BB_XXH128Fn hash;
    if (!hash) {
        void *module = dlopen("libxxhash.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!module) return 0;
        hash = (BB_XXH128Fn)dlsym(module, "XXH3_128bits");
        if (!hash) return 0;
    }
    const BB_XXH128 value = hash(at, bytes, 0);
    ((uint64_t *)out)[0] = value.low64;
    ((uint64_t *)out)[1] = value.high64;
    return 1;
}
