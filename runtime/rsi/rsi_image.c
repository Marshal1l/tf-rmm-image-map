/*
 * SPDX-License-Identifier: BSD-3-Clause
 * SPDX-FileCopyrightText: Copyright TF-RMM Contributors.
 */

#include <buffer.h>
#include <debug.h>
#include <granule.h>
#include <realm.h>
#include <rsi-handler.h>
#include <rsi-host-call.h>
#include <smc-rsi.h>
#include <status.h>
#include <rsi-image.h>
// get the rd_pa of cvm
//
void handle_rsi_get_rd_addr(struct rec *rec, struct rsi_result *res)
{
    res->action = UPDATE_REC_RETURN_TO_REALM;
    rmm_log("GET RD ADDR 0x%lx\n", granule_addr(rec->realm_info.g_rd));
    res->smc_res.x[0] = RSI_SUCCESS;
    res->smc_res.x[1] = granule_addr(rec->realm_info.g_rd);
}

// (guest_rd_pa,guest_reserved_ipa,image_reserved_ipa,map_size)
// map image cvm reserved region to guest
// ->modify the RTT of guest point to reserved region of image cvm
void handle_rsi_map_mem(struct rec *rec, struct rsi_result *res)
{
    struct s2tt_walk wi;
    unsigned long s2tte, *ll_table;
    struct s2_walk_result result;
    unsigned long guest_rd_pa = rec->regs[1];
    unsigned long guest_ipa = rec->regs[2];
    unsigned long image_ipa = rec->regs[3];
    unsigned long map_size = rec->regs[4];
    unsigned long image_pa;
    enum s2_walk_status status;
    //
    status = realm_ipa_to_pa(rec, image_ipa, &result);
    if (status == WALK_SUCCESS)
    {
        image_pa = result.pa;
        granule_unlock(result.llt);
    }
    else if (status == WALK_FAIL)
    {
        rmm_log("WALK FAIL\n");
        rmm_log("Failed to get pa for ipa: %#lx, %d\n", image_ipa, status);
        rmm_log("state of the failed ipa:%d", result.ripas_val);
        res->smc_res.x[0] = RSI_ERROR_INPUT;
        return;
    }
    else
    {
        rmm_log("WALK_INVALID_PARAMS\n");
        res->smc_res.x[0] = RSI_ERROR_INPUT;
        return;
    }
    //
    // get rd of guest
    struct granule *guest_g_rd = find_granule(guest_rd_pa);
    struct rd *guest_rd = buffer_granule_map(guest_g_rd, SLOT_RD);
    // get s2_ctx of guest
    struct s2tt_context *guest_s2_ctx = &guest_rd->s2_ctx;
    res->action = UPDATE_REC_RETURN_TO_REALM;
    while (map_size > 0)
    {
        // get pa of image cvm reserved
        status = realm_ipa_to_pa(rec, image_ipa, &result);
        if (status == WALK_SUCCESS)
        {
            image_pa = result.pa;
            granule_unlock(result.llt);
        }
        else if (status == WALK_FAIL)
        {
            rmm_log("WALK FAIL\n");
            rmm_log("Failed to get pa for ipa: %#lx, %d\n", image_ipa, status);
            rmm_log("state of the failed ipa:%d", result.ripas_val);
            res->smc_res.x[0] = RSI_ERROR_INPUT;
            return;
        }
        else
        {
            rmm_log("WALK_INVALID_PARAMS\n");
            res->smc_res.x[0] = RSI_ERROR_INPUT;
            return;
        }
        // get rtt of guest by s2_ctx of guest
        granule_lock(guest_s2_ctx->g_rtt, GRANULE_STATE_RTT);
        // find the rtt of guest_ipa
        s2tt_walk_lock_unlock(guest_s2_ctx, guest_ipa, S2TT_PAGE_LEVEL, &wi);
        ll_table = buffer_granule_map(wi.g_llt, SLOT_RTT);
        assert(ll_table != NULL);
        s2tt_invalidate_page(guest_s2_ctx, guest_ipa);
        // create rtt, map image_pa to guest_ipa
        s2tte = s2tte_create_assigned_ram(guest_s2_ctx, image_pa, S2TT_PAGE_LEVEL);
        if (!s2tte)
        {
            rmm_log("Failed to create_assigned_ram for : %#lx, %d\n", image_ipa, status);
            res->smc_res.x[0] = RSI_ERROR_INPUT;
            return;
        }
        s2tte_write(&ll_table[wi.index], s2tte);
        // Unlock the page table
        granule_unlock(wi.g_llt);
        // Unmap the page table
        buffer_unmap(ll_table);
        rmm_log("successfully map mem from image cvm to guest(size=%lu) ipa: %#lx pa: %#lx to ipa: %#lx\n",
                map_size,
                image_ipa,
                image_pa,
                guest_ipa);
        if (map_size < A_PAGE_SIZE)
            break;
        image_ipa += A_PAGE_SIZE;
        guest_ipa += A_PAGE_SIZE;
        map_size -= A_PAGE_SIZE;
    }
    buffer_unmap(guest_rd);
    res->smc_res.x[0] = RSI_SUCCESS;
    return;
}
