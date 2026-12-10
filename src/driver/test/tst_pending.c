/* Fort Firewall Driver: Test: Pending Packets */

#include "test.h"

#include "../common/fortdef.h"
#include "../fortdev.h"
#include "../fortpkt_pending.h"

#define TEST_PENDING_SECOND 10000000 /* the interrupt time's units */

static FORT_DEVICE g_test_pending_device;

typedef struct test_pending_alloc_ctx
{
    UINT32 count; /* the allocations, without the action's ones */

    BOOL fail;

    void (*func)(void); /* the one-time action during the allocation */
} TEST_PENDING_ALLOC_CTX;

static TEST_PENDING_ALLOC_CTX g_test_pending_alloc;

static BOOL test_pending_alloc_hook(void *ctx, SIZE_T size)
{
    UNUSED(size);

    TEST_PENDING_ALLOC_CTX *ac = ctx;

    if (ac->func != NULL) {
        void (*func)(void) = ac->func;
        ac->func = NULL;

        const UINT32 count = ac->count;
        func();
        ac->count = count;
    }

    ++ac->count;

    return !ac->fail;
}

static PFORT_PENDING test_pending_open(void)
{
    RtlZeroMemory(&g_test_pending_device, sizeof(FORT_DEVICE));
    fort_device_set(&g_test_pending_device);

    PFORT_PENDING pending = &g_test_pending_device.pending;
    fort_pending_open(pending);

    um_set_interrupt_time(0);

    return pending;
}

static void test_pending_close(PFORT_PENDING pending)
{
    um_set_mem_alloc_hook(NULL, NULL);

    fort_pending_clear(pending);

    assert(pending->packet_count == 0);
    assert(pending->decided_flows == NULL);

    fort_device_set(NULL);
}

static void test_pending_alloc_watch(void (*func)(void))
{
    const TEST_PENDING_ALLOC_CTX ac = { .func = func };
    g_test_pending_alloc = ac;

    um_set_mem_alloc_hook(&test_pending_alloc_hook, &g_test_pending_alloc);
}

/* The pended connection's packet */
static PFORT_PENDING_PACKET test_pending_add_conn(PFORT_PENDING pending, PCFORT_CONF_META_CONN conn)
{
    PFORT_PENDING_PACKET pkt = fort_mem_alloc(sizeof(FORT_PENDING_PACKET), FORT_PACKET_POOL_TAG);
    assert(pkt != NULL);

    RtlZeroMemory(pkt, sizeof(FORT_PENDING_PACKET));

    fort_pending_packet_conn_set(pkt, conn);

    pkt->next = pending->packets_head;
    pending->packets_head = pkt;
    pending->packet_count++;

    return pkt;
}

static void test_pending_add(PFORT_PENDING pending, UINT64 flow_id, UINT32 sender_proc_id)
{
    const FORT_CONF_META_CONN conn = {
        .sent_by_proc = (sender_proc_id != 0),
        .process_id = sender_proc_id,
        .flow_id = flow_id,
    };

    test_pending_add_conn(pending, &conn);
}

/* The program's connection redirected to the proxy's relay */
static void test_pending_add_proxied(PFORT_PENDING pending, UINT64 flow_id, UINT32 remote_ip)
{
    FORT_CONF_META_CONN conn = {
        .proxied = TRUE,
        .proxy_id = 2,
        .remote_port = 443,
        .flow_id = flow_id,
    };
    conn.remote_ip.v4 = remote_ip;

    PFORT_PENDING_PACKET pkt = test_pending_add_conn(pending, &conn);

    pkt->endpoint_handle = remote_ip;
}

static void test_pending_decided_flow_check(
        PFORT_PENDING pending, UINT16 index, UINT64 flow_id, UCHAR reason)
{
    assert(index < pending->decided_flow_count);

    PCFORT_PENDING_DECIDED_FLOW flow = &pending->decided_flows[index];

    assert(flow->flow_id == flow_id);
    assert(flow->reason == reason);
}

static UINT32 test_pending_sender_proc_id(PFORT_PENDING pending, UINT64 flow_id)
{
    FORT_FLOW_ORIGIN origin = { 0 };
    UINT64 endpoint_handle = 0;
    fort_pending_flow_origin(pending, flow_id, &origin, &endpoint_handle);

    return origin.sender_process_id;
}

/* The reauthorization without a kept decision allocates nothing */
static void test_pending_nothing_kept(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add(pending, 10, 0);
    test_pending_add(pending, 20, 0);

    test_pending_alloc_watch(NULL);

    const UINT64 flow_ids[] = { 10, 20 };
    assert(fort_pending_reauth_flows(pending, flow_ids, 2) == STATUS_SUCCESS);

    assert(pending->packet_count == 0);
    assert(pending->decided_flow_count == 0);

    /* Nothing walked */
    const UINT64 unknown_ids[] = { 30 };
    assert(fort_pending_block_flows(pending, unknown_ids, 1) == STATUS_SUCCESS);

    assert(pending->decided_flow_count == 0);
    assert(g_test_pending_alloc.count == 0);

    test_pending_close(pending);

    printf("test_pending_nothing_kept: OK\n");
}

/* The decisions are merged with the kept ones, sorted; the first reauthorization takes them */
static void test_pending_merge(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add(pending, 10, 0);
    test_pending_add(pending, 20, 0);
    test_pending_add(pending, 30, 0);
    test_pending_add(pending, 40, /*sender_proc_id=*/77);

    const UINT64 blocked_ids[] = { 30 };
    assert(fort_pending_block_flows(pending, blocked_ids, 1) == STATUS_SUCCESS);

    const UINT64 allowed_ids[] = { 10, 20 };
    assert(fort_pending_allow_flows(pending, allowed_ids, 2) == STATUS_SUCCESS);

    /* The connection sent by a process is kept without a decision */
    const UINT64 reauth_ids[] = { 40 };
    assert(fort_pending_reauth_flows(pending, reauth_ids, 1) == STATUS_SUCCESS);

    assert(pending->packet_count == 0);
    assert(pending->decided_flow_count == 4);

    test_pending_decided_flow_check(pending, 0, 10, FORT_CONN_REASON_ASK_ALLOWED);
    test_pending_decided_flow_check(pending, 1, 20, FORT_CONN_REASON_ASK_ALLOWED);
    test_pending_decided_flow_check(pending, 2, 30, FORT_CONN_REASON_ASK_BLOCKED);
    test_pending_decided_flow_check(pending, 3, 40, FORT_CONN_REASON_UNKNOWN);

    assert(fort_pending_flow_reason(pending, 20, /*take=*/FALSE) == FORT_CONN_REASON_ASK_ALLOWED);
    assert(pending->decided_flow_count == 4);

    assert(fort_pending_flow_reason(pending, 20, /*take=*/TRUE) == FORT_CONN_REASON_ASK_ALLOWED);
    assert(fort_pending_flow_reason(pending, 20, /*take=*/TRUE) == FORT_CONN_REASON_UNKNOWN);
    assert(pending->decided_flow_count == 3);

    /* The connection's sending process is found till the expiration */
    assert(fort_pending_flow_reason(pending, 40, /*take=*/TRUE) == FORT_CONN_REASON_UNKNOWN);
    assert(test_pending_sender_proc_id(pending, 40) == 77);
    assert(test_pending_sender_proc_id(pending, 10) == 0);
    assert(pending->decided_flow_count == 3);

    test_pending_close(pending);

    printf("test_pending_merge: OK\n");
}

/* The not taken decision expires, the next decision drops it */
static void test_pending_expire(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add(pending, 10, 0);
    test_pending_add(pending, 20, 0);

    um_set_interrupt_time(5 * TEST_PENDING_SECOND);

    const UINT64 timed_out_ids[] = { 10 };
    assert(fort_pending_timeout_flows(pending, timed_out_ids, 1) == STATUS_SUCCESS);

    um_set_interrupt_time((5 + FORT_PENDING_DECIDED_FLOW_SECONDS) * TEST_PENDING_SECOND - 1);
    assert(test_pending_sender_proc_id(pending, 10) == 0);
    assert(pending->decided_flow_count == 1);

    um_set_interrupt_time((5 + FORT_PENDING_DECIDED_FLOW_SECONDS) * TEST_PENDING_SECOND);
    assert(fort_pending_flow_reason(pending, 10, /*take=*/TRUE) == FORT_CONN_REASON_UNKNOWN);
    assert(pending->decided_flow_count == 1);

    const UINT64 blocked_ids[] = { 20 };
    assert(fort_pending_block_flows(pending, blocked_ids, 1) == STATUS_SUCCESS);

    assert(pending->decided_flow_count == 1);
    test_pending_decided_flow_check(pending, 0, 20, FORT_CONN_REASON_ASK_BLOCKED);

    test_pending_close(pending);

    printf("test_pending_expire: OK\n");
}

static void test_pending_proxied_origin_check(
        PFORT_PENDING pending, UINT64 flow_id, UINT32 remote_ip)
{
    FORT_FLOW_ORIGIN origin = { 0 };
    UINT64 endpoint_handle = 0;
    assert(fort_pending_flow_origin(pending, flow_id, &origin, &endpoint_handle));

    assert(origin.proxied);
    assert(!origin.remote_ip6);
    assert(origin.remote.proxy_id == 2);
    assert(origin.remote.port == 443);
    assert(origin.remote.ip.v4 == remote_ip);
    assert(endpoint_handle == remote_ip);
}

/* The proxied connections keep their original remote and socket for their reauthorizations */
static void test_pending_proxied(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add_proxied(pending, 10, 0x08080808);
    test_pending_add_proxied(pending, 20, 0x01010101);
    test_pending_add_proxied(pending, 30, 0x09090909);

    const UINT64 allowed_ids[] = { 10 };
    assert(fort_pending_allow_flows(pending, allowed_ids, 1) == STATUS_SUCCESS);

    const UINT64 blocked_ids[] = { 20 };
    assert(fort_pending_block_flows(pending, blocked_ids, 1) == STATUS_SUCCESS);

    /* Rechecked by the changed conf without a decision */
    const UINT64 reauth_ids[] = { 30 };
    assert(fort_pending_reauth_flows(pending, reauth_ids, 1) == STATUS_SUCCESS);

    assert(pending->packet_count == 0);
    assert(pending->decided_flow_count == 3);

    test_pending_decided_flow_check(pending, 2, 30, FORT_CONN_REASON_UNKNOWN);

    /* The first reauthorization takes the decision, the next ones find the origin */
    assert(fort_pending_flow_reason(pending, 10, /*take=*/TRUE) == FORT_CONN_REASON_ASK_ALLOWED);
    assert(fort_pending_flow_reason(pending, 20, /*take=*/TRUE) == FORT_CONN_REASON_ASK_BLOCKED);
    assert(pending->decided_flow_count == 3);

    test_pending_proxied_origin_check(pending, 10, 0x08080808);
    test_pending_proxied_origin_check(pending, 20, 0x01010101);
    test_pending_proxied_origin_check(pending, 30, 0x09090909);

    test_pending_close(pending);

    printf("test_pending_proxied: OK\n");
}

static void test_pending_add_flow_99(void)
{
    test_pending_add(&g_test_pending_device.pending, 99, 0);
}

/* The connection pended during the decision's allocation doesn't fail it */
static void test_pending_pended_meanwhile(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add(pending, 10, 0);

    test_pending_alloc_watch(&test_pending_add_flow_99);

    const UINT64 allowed_ids[] = { 10 };
    assert(fort_pending_allow_flows(pending, allowed_ids, 1) == STATUS_SUCCESS);

    assert(g_test_pending_alloc.count == 1);
    assert(pending->packet_count == 1);
    assert(pending->packets_head->flow_id == 99);

    assert(fort_pending_flow_reason(pending, 10, /*take=*/TRUE) == FORT_CONN_REASON_ASK_ALLOWED);

    test_pending_close(pending);

    printf("test_pending_pended_meanwhile: OK\n");
}

static void test_pending_block_flow_20(void)
{
    const UINT64 blocked_ids[] = { 20 };
    assert(fort_pending_block_flows(&g_test_pending_device.pending, blocked_ids, 1)
            == STATUS_SUCCESS);
}

/* The decision kept during the decision's allocation: retried with more room */
static void test_pending_decided_meanwhile(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add(pending, 10, 0);
    test_pending_add(pending, 20, 0);

    test_pending_alloc_watch(&test_pending_block_flow_20);

    const UINT64 allowed_ids[] = { 10 };
    assert(fort_pending_allow_flows(pending, allowed_ids, 1) == STATUS_SUCCESS);

    /* The first one is too small */
    assert(g_test_pending_alloc.count == 2);

    assert(pending->packet_count == 0);
    assert(pending->decided_flow_count == 2);

    test_pending_decided_flow_check(pending, 0, 10, FORT_CONN_REASON_ASK_ALLOWED);
    test_pending_decided_flow_check(pending, 1, 20, FORT_CONN_REASON_ASK_BLOCKED);

    test_pending_close(pending);

    printf("test_pending_decided_meanwhile: OK\n");
}

/* Without the memory the connection is completed without its kept decision */
static void test_pending_no_memory(void)
{
    PFORT_PENDING pending = test_pending_open();

    test_pending_add(pending, 10, 0);

    test_pending_alloc_watch(NULL);
    g_test_pending_alloc.fail = TRUE;

    const UINT64 allowed_ids[] = { 10 };
    assert(fort_pending_allow_flows(pending, allowed_ids, 1) == STATUS_INSUFFICIENT_RESOURCES);

    assert(pending->packet_count == 0);
    assert(pending->decided_flow_count == 0);

    test_pending_close(pending);

    printf("test_pending_no_memory: OK\n");
}

static void tst_pending_main(void)
{
    test_pending_nothing_kept();
    test_pending_merge();
    test_pending_expire();
    test_pending_proxied();
    test_pending_pended_meanwhile();
    test_pending_decided_meanwhile();
    test_pending_no_memory();
}
