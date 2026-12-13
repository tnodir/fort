/* Fort Firewall Redirect Callouts */

#include "fortcout_redir.h"

#include "common/fortguid.h"

#include "fortcout.h"
#include "fortstat.h"
#include "forttrace.h"

// @CodeScene(disable:"Excess Number of Function Arguments")
static void NTAPI fort_callout_redir_classify(const FWPS_INCOMING_VALUES0 *inFixedValues,
        const FWPS_INCOMING_METADATA_VALUES0 *inMetaValues, void *layerData,
        const void *classifyContext, const FWPS_FILTER1 *filter, UINT64 flowContext,
        FWPS_CLASSIFY_OUT0 *classifyOut)
{
    UNUSED(inFixedValues);
    UNUSED(inMetaValues);
    UNUSED(layerData);
    UNUSED(classifyContext);
    UNUSED(filter);
    UNUSED(flowContext);

    if ((classifyOut->rights & FWPS_RIGHT_ACTION_WRITE) != 0) {
        fort_callout_classify_continue(classifyOut);
    }
}

static NTSTATUS NTAPI fort_callout_redir_notify(
        FWPS_CALLOUT_NOTIFY_TYPE notifyType, const GUID *filterKey, FWPS_FILTER1 *filter)
{
    UNUSED(notifyType);
    UNUSED(filterKey);
    UNUSED(filter);

    return STATUS_SUCCESS;
}

typedef struct fort_redirect_callout
{
    const GUID *key;
    FWPS_CALLOUT_CLASSIFY_FN1 classifyFn;
} FORT_REDIRECT_CALLOUT;

static const FORT_REDIRECT_CALLOUT g_redirCallouts[FORT_REDIRECT_CALLOUT_IDS_COUNT] = {
    [FORT_REDIRECT_CONNECT4_ID] = { &FORT_GUID_CALLOUT_CONNECT_REDIRECT_V4,
            &fort_callout_redir_classify },
    [FORT_REDIRECT_CONNECT6_ID] = { &FORT_GUID_CALLOUT_CONNECT_REDIRECT_V6,
            &fort_callout_redir_classify },
};

static NTSTATUS fort_callout_redir_register(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    for (int i = 0; i < FORT_REDIRECT_CALLOUT_IDS_COUNT; ++i) {
        const FWPS_CALLOUT1 callout = {
            .calloutKey = *g_redirCallouts[i].key,
            .classifyFn = g_redirCallouts[i].classifyFn,
            .notifyFn = &fort_callout_redir_notify,
        };

        const NTSTATUS status = FwpsCalloutRegister1(device, &callout, &redirect->callout_ids[i]);
        if (!NT_SUCCESS(status)) {
            LOG("Callout Redirect Register: Error: %x\n", status);
            /* The callout's index follows the stat ones' */
            TRACE(FORT_CALLOUT_REGISTER_ERROR, status, FORT_STAT_CALLOUT_IDS_COUNT + i, 0);
            return status;
        }
    }

    return STATUS_SUCCESS;
}

static NTSTATUS fort_callout_redir_create(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    const NTSTATUS status = FwpsRedirectHandleCreate0(&FORT_GUID_PROVIDER, 0, &redirect->handle);
    if (!NT_SUCCESS(status)) {
        LOG("Redirect Handle Create: Error: %x\n", status);
        /* The index after the redirect callouts' */
        TRACE(FORT_CALLOUT_REGISTER_ERROR, status,
                FORT_STAT_CALLOUT_IDS_COUNT + FORT_REDIRECT_CALLOUT_IDS_COUNT, 0);
        redirect->handle = NULL;
        return status;
    }

    return fort_callout_redir_register(redirect, device);
}

FORT_API void fort_callout_redir_install(PFORT_REDIRECT redirect, PDEVICE_OBJECT device)
{
    /* On an error the driver works without the redirect: its filters permit the connections of
     * the unregistered callouts, ALE auth blocks the proxied programs' ones */
    if (!NT_SUCCESS(fort_callout_redir_create(redirect, device))) {
        fort_callout_redir_remove(redirect);
    }
}

FORT_API void fort_callout_redir_remove(PFORT_REDIRECT redirect)
{
    for (int i = 0; i < FORT_REDIRECT_CALLOUT_IDS_COUNT; ++i) {
        fort_callout_unregister(&redirect->callout_ids[i]);
    }

    if (redirect->handle != NULL) {
        FwpsRedirectHandleDestroy0(redirect->handle);
        redirect->handle = NULL;
    }
}
