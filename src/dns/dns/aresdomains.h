#ifndef ARESDOMAINS_H
#define ARESDOMAINS_H

#ifdef __cplusplus
extern "C" {
#endif

struct ares_channeldata;

typedef void (*AresDomainFunc)(const char *domain, void *arg);

// Calls back each search domain of the channel, under its lock: c-ares has no public function for
// the domains read from the system (ares_save_options() returns only the ARES_OPT_DOMAINS ones)
void ares_channel_domains(const struct ares_channeldata *channel, AresDomainFunc func, void *arg);

#ifdef __cplusplus
}
#endif

#endif // ARESDOMAINS_H
