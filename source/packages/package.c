/*
 * package.c - registry of the packages compiled into the firmware.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
#include <stddef.h>
#include "packages/package.h"

static const package_t *const s_all[] = { &g_pkg_water, &g_pkg_silo };

const package_t *package_find(uint16_t pkg_id)
{
    for (size_t i = 0; i < sizeof(s_all) / sizeof(s_all[0]); i++)
    {
        if (s_all[i]->pkg_id == pkg_id)
        {
            return s_all[i];
        }
    }
    return NULL;
}
