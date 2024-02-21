/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2024 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>

#include <amxp/amxp.h>
#include <amxp/amxp_signal.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>

#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include "mod_syslogng_config.h"

static bool syslogng_action_populate_sources(amxc_var_t* action, FILE* fp) {
    bool has_sources = false;
    amxc_var_for_each(source, GET_ARG(action, "sources")) {
        has_sources = true;
        fprintf(fp, "\tsource(s_%s);\n", GET_CHAR(source, NULL));
    }
    return has_sources;
}

static bool syslogng_action_populate_destinations(amxc_var_t* action, FILE* fp) {
    bool has_destinations = false;
    amxc_var_for_each(destination, GET_ARG(action, "destinations")) {
        has_destinations = true;
        fprintf(fp, "\tdestination(d_%s);\n", GET_CHAR(destination, NULL));
    }
    return has_destinations;
}

static bool syslogng_action_filter_must_drop_unmatched(amxc_var_t* cfg_filter) {
    bool rv = false;
    const char* severity = NULL;
    const char* severity_cmp_act = NULL;
    when_null_trace(cfg_filter, exit, ERROR, "no filter config found");

    severity = GET_CHAR(cfg_filter, "severity");
    when_str_empty(severity, exit);
    when_true(strcmp(severity, "None") == 0, exit);
    when_true(strcmp(severity, "All") == 0, exit);

    severity_cmp_act = GET_CHAR(cfg_filter, "severity_cmp_act");
    when_str_empty(severity_cmp_act, exit);
    when_false(strcmp(severity, "Stop") == 0, exit);

    rv = true;
exit:
    return rv;
}

static bool syslogng_action_populate_filters(amxc_var_t* action, amxc_var_t* config, FILE* fp) {
    bool has_filters = false;
    amxc_var_t* cfg_filters = GET_ARG(config, "filters");
    amxc_var_t* act_filters = GET_ARG(action, "filters");

    amxc_var_for_each(act_filter, act_filters) {
        const char* filter_id = GET_CHAR(act_filter, NULL);
        amxc_var_t* cfg_filter = GET_ARG(cfg_filters, filter_id);
        bool drop_unmatched = syslogng_action_filter_must_drop_unmatched(cfg_filter);

        if(drop_unmatched) {
            fprintf(fp,
                    "\tif {\n"
                    "\t");
        }
        fprintf(fp, "\tfilter(f_%s);\n", filter_id);
        if(drop_unmatched) {
            fprintf(fp,
                    "\t\tflags(drop-unmatched);\n" // Drop message and don't try to further process in other log(/"Action") handlers
                    "\t};\n");
        }

        has_filters = true;
    }
    return has_filters;
}

static bool syslogng_action_populate(const char* id, amxc_var_t* action, amxc_var_t* config, FILE* fp) {
    bool rv = false;

    when_str_empty_trace(id, exit, ERROR, "action missing id");
    rv = true;

    rv &= fprintf_success(fp, "\nlog {\n");
    rv &= syslogng_action_populate_sources(action, fp);
    syslogng_action_populate_filters(action, config, fp);
    rv &= syslogng_action_populate_destinations(action, fp);
    rv &= fprintf_success(fp, "};\n");
exit:
    return rv;
}

bool syslogng_actions_populate(amxc_var_t* config, FILE* fp) {
    bool rv = false;
    when_null(config, exit);
    when_null(fp, exit);
    rv = true;

    amxc_var_for_each(action, GET_ARG(config, "actions")) {
        const char* id = amxc_var_key(action);
        if(!syslogng_action_populate(id, action, config, fp)) {
            SAH_TRACEZ_WARNING(ME, "populate action failed: %s", id);
            rv = false;
        }
    }

exit:
    return rv;
}
