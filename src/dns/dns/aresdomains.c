#include "aresdomains.h"

#include <ares_private.h>

void ares_channel_domains(const struct ares_channeldata *channel, AresDomainFunc func, void *arg)
{
    ares_channel_lock(channel);

    for (size_t i = 0; i < channel->ndomains; ++i) {
        func(channel->domains[i], arg);
    }

    ares_channel_unlock(channel);
}
