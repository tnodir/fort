/* Fort Firewall Driver Amalgamated */

#define FORT_AMALG
#define FORT_DRIVER

/*
#define FORT_DEBUG
#define FORT_DEBUG_STACK
*/

#include "common/fortcmnutl.c"
#include "common/fortconf.c"
#include "common/fortconf_app.c"
#include "common/fortconf_bind.c"
#include "common/fortconf_conn.c"
#include "common/fortconf_proxy.c"
#include "common/fortconf_valid.c"
#include "common/fortcountry.c"
#include "common/fortlog.c"
#include "common/fortprov.c"
#include "common/fort_wildmatch.c"

#include "loader/fortmm_imp.c"
#include "proxycb/fortpcb_dst.c"

#include "forttlsf.c"
#include "forttds.c"

#include "fortbuf.c"
#include "fortcb.c"
#include "fortcnf.c"
#include "fortcnf_conf.c"
#include "fortcnf_country.c"
#include "fortcnf_group.c"
#include "fortcnf_host.c"
#include "fortcnf_rule.c"
#include "fortcnf_zone.c"
#include "fortdbg.c"
#include "fortmod.c"
#include "fortpkt.c"
#include "fortpkt_pending.c"
#include "fortpkt_shaper.c"
#include "fortpool.c"
#include "fortps.c"
#include "fortps_file.c"
#include "fortpsname.c"
#include "fortstat.c"
#include "fortscb.c"
#include "fortthr.c"
#include "forttmr.c"
#include "forttrace.c"
#include "fortutl.c"
#include "fortwrk.c"
#include "fortcout.c"
#include "fortcout_ale.c"
#include "fortcout_bind.c"
#include "fortcout_pkt.c"
#if !defined(FORT_WIN7_COMPAT)
#    include "fortcout_proxy.c"
#    include "fortcout_redir.c"
#endif
#include "fortdev.c"
#include "fortdrv.c"
