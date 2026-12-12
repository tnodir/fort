#ifndef ARESPRIVATE_H
#define ARESPRIVATE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ares_channeldata;

typedef void (*AresDomainFunc)(const char *domain, void *arg);

// Calls back each search domain of the channel, under its lock: c-ares has no public function for
// the domains read from the system (ares_save_options() returns only the ARES_OPT_DOMAINS ones)
void ares_channel_domains(const struct ares_channeldata *channel, AresDomainFunc func, void *arg);

// Removes the loopback servers from the channel's ones read from the system, when they changed
// since the generation given (updated), and returns the count of the servers left. They stay the
// system's (unlike by ares_set_servers_csv()): c-ares re-reads them on the network's changes.
size_t ares_channel_remove_loopback_servers(struct ares_channeldata *channel, size_t *generation);

#ifdef __cplusplus
}
#endif

#endif // ARESPRIVATE_H
