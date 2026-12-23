// np/np_manager.cpp and np/np_common.cpp are net/manager.blood now, np/np_auth.cpp net/auth.blood and
// np/np_utility/np_utility.cpp net/lookup.blood. Here: the way to NpHandler, and what the rest of C++ calls of them.
#include "port_net.h"
#include "common/assert.h"
#include "common/logging/log.h"
#include "core/emulator_settings.h"
#include "core/libraries/kernel/kernel.h"
#include "core/libraries/kernel/process.h"
#include "core/libraries/kernel/threads.h"
#include "core/libraries/np/np_auth.h"
#include "core/libraries/np/np_common.h"
#include "core/libraries/np/np_handler/np_handler.h"
#include "core/libraries/np/np_manager.h"
#include "core/libraries/np/np_utility/np_utility.h"
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>

BLOOD(void, net_np_start, (u32 enabled, s32 firmware))
BLOOD(void, net_np_event, (s32 user, u32 state))
BLOOD(s32, net_np_id, (s32 user, void *to))
BLOOD(s32, net_np_account, (s32 user, u64 *to))
BLOOD(s32, net_np_name_valid, (const void *name))
BLOOD(void, net_auth_start, (u32 enabled))
BLOOD(void, net_lookup_found, (u64 request, s32 result, const char *name, u64 bytes))

using namespace Libraries::Np;
static NpHandler &Handler() { return NpHandler::GetInstance(); }

extern "C" s32 host_manager_user_of(const OrbisNpOnlineId *name) { return Handler().GetUserIdByOnlineId(*name); }
extern "C" u32 host_manager_signed_in(s32 user) { return Handler().IsPsnSignedIn(user); }
extern "C" void host_manager_id_of(s32 user, OrbisNpId *to) { *to = Handler().GetNpId(user); }
extern "C" u64 host_manager_account_of(s32 user) { return Handler().GetAccountId(user); }
extern "C" void host_manager_resolve(s32 user, const char *name, u64 request) {
    Handler().ResolveOnlineId(user, name, [request](s32 result, u64, const std::string &found) {
        net_lookup_found(request, result, found.data(), found.size());
    });
}

namespace Libraries::Np::NpManager {
static std::map<std::string, std::function<void()>> g_callbacks;
static std::mutex g_callbacks_mutex;

void RegisterNpCallback(std::string key, std::function<void()> cb) {
    std::scoped_lock lk{g_callbacks_mutex};
#line 1201 "np_manager.cpp"
    LOG_DEBUG(Lib_NpManager, "registering callback processing for {}", key);
    g_callbacks.emplace(key, cb);
}
extern "C" void host_manager_run_callbacks() {
    std::scoped_lock lk{g_callbacks_mutex};
    for (auto &[key, cb] : g_callbacks) cb();
}

s32 PS4_SYSV_ABI sceNpGetNpId(UserService::OrbisUserServiceUserId user, OrbisNpId *to) { return net_np_id(user, to); }
s32 PS4_SYSV_ABI sceNpGetAccountIdA(UserService::OrbisUserServiceUserId user, u64 *to) { return net_np_account(user, to); }

void InitializeRuntime() {
    s32 firmware = -1;
    ASSERT_MSG(Kernel::sceKernelGetCompiledSdkVersion(&firmware) == ORBIS_OK, "Failed to get compiled SDK version.");
    net_np_start(EmulatorSettings.IsShadNetEnabled(), firmware);
    // Before Initialize(), which signs in.
    Handler().RegisterStateCallback([](UserService::OrbisUserServiceUserId user, OrbisNpState state) { net_np_event(user, u32(state)); }, nullptr);
    Handler().Initialize();
}
// The game gets its functions from net.imports().
void RegisterLib(Core::Loader::SymbolsResolver *) {}
} // namespace Libraries::Np::NpManager

namespace Libraries::Np::NpAuth {
void RegisterLib(Core::Loader::SymbolsResolver *) { net_auth_start(EmulatorSettings.IsShadNetEnabled()); }
} // namespace Libraries::Np::NpAuth

namespace Libraries::Np::NpUtility {
void RegisterLib(Core::Loader::SymbolsResolver *) {}
} // namespace Libraries::Np::NpUtility

// The threads of the sockets' and the players' C++, which are the game's kind of thread.
namespace Libraries::Np::NpCommon {
static s32 Result(int rc) { return rc <= 0 ? rc : Kernel::ErrnoToSceKernelError(rc); }

// Priority and affinity are not used (gpu/bbnet/bbnet_glue.cpp).
s32 PS4_SYSV_ABI sceNpCreateThread(Kernel::PthreadT *thread, NpThreadEntry start_routine, void *arg, s32 priority, u64 stack_size,
                                   u64 affinity_mask, const char *name) {
#line 283 "np_common.cpp"
    LOG_DEBUG(Lib_NpCommon, "thread={:p} start={:#x} arg={:p} priority={} stack={:#x} affinity={:#x} name={:p}", fmt::ptr(thread), reinterpret_cast<u64>(start_routine), fmt::ptr(arg), priority, stack_size, affinity_mask, fmt::ptr(name));
    Kernel::PthreadAttrT attr = nullptr;
    int rc = Kernel::posix_pthread_attr_init(&attr);
    if (rc != 0) return Result(rc);
    rc = Kernel::posix_pthread_attr_setstacksize(&attr, stack_size);
    if (rc == 0) rc = Kernel::posix_pthread_create_name_np(thread, &attr, start_routine, arg, name);
    Kernel::posix_pthread_attr_destroy(&attr);
    return Result(rc);
}
u32 PS4_SYSV_ABI sceNpJoinThread(Kernel::PthreadT thread, void **ret) {
#line 322 "np_common.cpp"
    LOG_DEBUG(Lib_NpCommon, "thread={:p} ret={:p}", fmt::ptr(thread), fmt::ptr(ret));
    return u32(Result(Kernel::posix_pthread_join(thread, ret)));
}
s32 PS4_SYSV_ABI sceNpIntIsValidOnlineId(const OrbisNpOnlineId *id) {
#line 367 "np_common.cpp"
    LOG_DEBUG(Lib_NpCommon, "online_id={:p}", fmt::ptr(id));
    return net_np_name_valid(id);
}
// The console's system, as sceKernelGetSystemSwVersion (gpu/bbnet/bbnet_glue.cpp) has it.
void PS4_SYSV_ABI sceNpGetSdkVersion(char *to) {
#line 395 "np_common.cpp"
    LOG_DEBUG(Lib_NpCommon, "called");
    std::memcpy(to, "11.00", 6);
}
void RegisterLib(Core::Loader::SymbolsResolver *) {}
} // namespace Libraries::Np::NpCommon
