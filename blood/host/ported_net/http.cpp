// network/http.cpp, http2.cpp and ssl2.cpp are net/http.blood, http_url.blood and http_send.blood now, with
// windows_trust.h: WinHTTP has Windows' certificates. Nothing calls HTTP/2 or the second web API: they only registered
// themselves for games that import them.
#include "port_net.h"
#include "core/libraries/network/http.h"
#include "core/libraries/network/http2.h"
#include "core/libraries/network/ssl2.h"
#include "core/libraries/np/np_web_api2/np_web_api2.h"
namespace Libraries::Http {
BLOOD(int, net_http_create_template, (int context, const char *agent, int version, int proxy))
BLOOD(int, net_http_delete_template, (int id))
BLOOD(int, net_http_create_connection, (int id, const char *url, u32 keep_alive))
BLOOD(int, net_http_delete_connection, (int id))
BLOOD(int, net_http_create_request, (int id, int method, const char *url, u64 length))
BLOOD(int, net_http_delete_request, (int id))
BLOOD(int, net_http_send, (int id, const void *body, u64 size))
BLOOD(int, net_http_read, (int id, void *to, u64 size))
BLOOD(int, net_http_status, (int id, int *status))
BLOOD(int, net_http_all_headers, (int id, char **head, u64 *size))
BLOOD(int, net_http_add_header, (int id, const char *name, const char *value, int mode))

int PS4_SYSV_ABI sceHttpCreateTemplate(int c, const char *a, int v, int p) { return net_http_create_template(c, a, v, p); }
int PS4_SYSV_ABI sceHttpDeleteTemplate(int id) { return net_http_delete_template(id); }
int PS4_SYSV_ABI sceHttpCreateConnectionWithURL(int id, const char *url, bool keep) { return net_http_create_connection(id, url, keep); }
int PS4_SYSV_ABI sceHttpDeleteConnection(int id) { return net_http_delete_connection(id); }
int PS4_SYSV_ABI sceHttpCreateRequestWithURL(int id, s32 method, const char *url, u64 n) { return net_http_create_request(id, method, url, n); }
int PS4_SYSV_ABI sceHttpDeleteRequest(int id) { return net_http_delete_request(id); }
int PS4_SYSV_ABI sceHttpSendRequest(int id, const void *body, u64 n) { return net_http_send(id, body, n); }
int PS4_SYSV_ABI sceHttpReadData(s32 id, void *to, u64 n) { return net_http_read(id, to, n); }
int PS4_SYSV_ABI sceHttpGetStatusCode(int id, int *status) { return net_http_status(id, status); }
int PS4_SYSV_ABI sceHttpGetAllResponseHeaders(int id, char **head, u64 *n) { return net_http_all_headers(id, head, n); }
int PS4_SYSV_ABI sceHttpAddRequestHeader(int id, const char *name, const char *value, s32 mode) { return net_http_add_header(id, name, value, mode); }
void RegisterLib(Core::Loader::SymbolsResolver *) {}
} // namespace Libraries::Http
namespace Libraries::Http2 { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
namespace Libraries::Ssl2 { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
namespace Libraries::Np::NpWebApi2 { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
