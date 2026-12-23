// network/http.cpp, http2.cpp and ssl2.cpp are net/http.blood, http_url.blood and http_send.blood now, with
// windows_trust.h: WinHTTP has Windows' certificates. Nothing calls HTTP/2 or the second web API: they only registered
// themselves for games that import them.
#include "port_net.h"
#include "core/libraries/network/http.h"
#include "core/libraries/network/http2.h"
#include "core/libraries/network/ssl2.h"
#include "core/libraries/np/np_web_api2/np_web_api2.h"
namespace Libraries::Http { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
namespace Libraries::Http2 { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
namespace Libraries::Ssl2 { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
namespace Libraries::Np::NpWebApi2 { void RegisterLib(Core::Loader::SymbolsResolver *) {} }
