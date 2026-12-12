#include "aresprivate.h"

#include <ares_private.h>

void ares_channel_domains(const struct ares_channeldata *channel, AresDomainFunc func, void *arg)
{
    ares_channel_lock(channel);

    for (size_t i = 0; i < channel->ndomains; ++i) {
        func(channel->domains[i], arg);
    }

    ares_channel_unlock(channel);
}

static int ares_addr_is_loopback(const struct ares_addr *addr)
{
    if (addr->family == AF_INET) {
        /* 127.0.0.0/8 */
        return ((const unsigned char *) &addr->addr.addr4)[0] == 127;
    }

    if (addr->family == AF_INET6) {
        static const unsigned char loopback6[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            1 };

        return memcmp(&addr->addr.addr6, loopback6, sizeof(loopback6)) == 0;
    }

    return 0;
}

static int ares_server_idx_cmp(const void *a, const void *b)
{
    const size_t ia = (*(const ares_server_t *const *) a)->idx;
    const size_t ib = (*(const ares_server_t *const *) b)->idx;

    return (ia > ib) - (ia < ib);
}

static ares_status_t ares_servers_append(const ares_channel_t *channel, ares_llist_t **list,
        const ares_server_t *const *servers, size_t count)
{
    ares_status_t status = ARES_SUCCESS;

    for (size_t i = 0; i < count && status == ARES_SUCCESS; ++i) {
        const ares_server_t *server = servers[i];

        status = ares_sconfig_append(
                channel, list, &server->addr, server->udp_port, server->tcp_port, server->ll_iface);
    }

    return status;
}

/* Appends the servers but the loopback ones to the list, in the system's order */
static ares_status_t ares_servers_without_loopback(
        const ares_channel_t *channel, ares_llist_t **list, ares_bool_t *removed)
{
    const size_t count = ares_slist_len(channel->servers);
    if (count == 0)
        return ARES_SUCCESS;

    /* The list is ordered by the servers' failures, their indexes are in the system's order (sorted
     * by them, as duplicates are possible after a failed update) */
    const ares_server_t **servers = ares_malloc(count * sizeof(*servers));
    if (servers == NULL)
        return ARES_ENOMEM;

    size_t n = 0;

    for (ares_slist_node_t *node = ares_slist_node_first(channel->servers); node != NULL;
            node = ares_slist_node_next(node)) {
        const ares_server_t *server = ares_slist_node_val(node);

        if (!ares_addr_is_loopback(&server->addr)) {
            servers[n++] = server;
        }
    }

    *removed = (n != count);

    ares_status_t status = ARES_SUCCESS;

    if (*removed) {
        qsort(servers, n, sizeof(*servers), ares_server_idx_cmp);
        status = ares_servers_append(channel, list, servers, n);
    }

    ares_free(servers);

    return status;
}

size_t ares_channel_remove_loopback_servers(struct ares_channeldata *channel, size_t *generation)
{
    ares_channel_lock(channel);

    if (channel->servers_generation != *generation) {
        ares_llist_t *list = NULL;
        ares_bool_t removed = ARES_FALSE;

        ares_status_t status = ares_servers_without_loopback(channel, &list, &removed);
        if (status == ARES_SUCCESS && removed) {
            status = ares_servers_update(channel, list, ARES_FALSE);
        }

        /* Else retried by the next call */
        if (status == ARES_SUCCESS) {
            *generation = channel->servers_generation;
        }

        ares_llist_destroy(list);
    }

    const size_t count = ares_slist_len(channel->servers);

    ares_channel_unlock(channel);

    return count;
}
