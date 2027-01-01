#include "mantis/lib/classes/mchannel/channel_usage.h"

std::string mantis::to_string(channel_usage usage) {
    switch (usage) {
    case channel_usage::FREE:
        return "free";
    case channel_usage::SINGLE:
        return "single";
    case channel_usage::PIPE:
        return "pipe";
    case channel_usage::DEAD:
        return "dead";
    }
    return "unknown";
}
