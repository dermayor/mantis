#include "mantis/detail/driver_impl/virtual/socket/net_utils/msocket_params.h"

bool mantis::params::msocket_params::compare(const msocket_params& specific, const msocket_params& general) {
    if (!specific.host.empty() && specific.host != general.host) {
        return false;
    }

    if (specific.port != UNSET && specific.port != general.port) {
        return false;
    }

    return specific.type == UNSET || specific.type == general.type;
}
