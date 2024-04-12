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
#include <unistd.h>
#include <limits.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>
#include <amxp/amxp.h>
#include <amxd/amxd_common.h>
#include <amxb/amxb.h>

#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include <netmodel/client.h>

#include "tr181-syslog.h"
#include "tr181-syslog_main.h"
#include "tr181-syslog_dm.h"
#include "tr181-syslog_config.h"
#include "tr181-syslog_controller.h"

typedef struct {
    bool dm_valid;
    bool updated;
    char* controller;
} syslog_statuses_t;

typedef struct {
    amxm_module_t* mod;
    syslog_statuses_t status;
    bool network_available;
} syslog_t;
static syslog_t syslog = {.mod = NULL, .status = {.updated = true, .controller = NULL}};

syslog_object_ref_t syslog_object_get_ref(amxd_object_t* obj) {
    SAH_TRACEZ_IN(ME);
    syslog_object_ref_t ref = {
        .index = amxd_object_get_index(obj),
        .alias = GET_CHAR(amxd_object_get_param_value(obj, "Alias"), NULL),
        .obj = obj,
    };
    SAH_TRACEZ_OUT(ME);
    return ref;
}

static void syslog_status_update(void) {
    SAH_TRACEZ_IN(ME);
    const char* status = "Error";
    when_false_status(syslog_dm_get_enable(), exit, status = "Disabled");
    when_false_status(syslog.status.dm_valid, exit, status = "Error_Misconfigured");
    when_false(syslog.status.updated, exit);
    when_str_empty(syslog.status.controller, exit);
    status = syslog.status.controller;
exit:
    syslog_dm_set_status(status);
    SAH_TRACEZ_OUT(ME);
}

void syslog_update(void) {
    SAH_TRACEZ_IN(ME);
    bool enable = syslog_dm_get_enable();
    amxc_var_t config;
    amxc_var_init(&config);

    syslog.status.dm_valid = syslog_config_parse_dm(&config);
    if(!syslog.status.dm_valid) {
        SAH_TRACEZ_ERROR(ME, "something was misconfigured");
        // Keep going so we can still start syslog with the partial or default config
    }

    syslog.status.updated = syslog_controller_update(enable, &config);
    when_false_trace(syslog.status.updated, exit, ERROR, "failed to update syslog controller");
exit:
    syslog_status_update();
    amxc_var_clean(&config);
    SAH_TRACEZ_OUT(ME);
}

/**
 * syslog-ng will hang until the local hostname is resolvable
 * This is a workaround to have a resolvable hostname when syslog-ng boots
 */
static void make_sure_hostname_is_resolvable(void) {
    int rv = -1;
    char hostname_old[HOST_NAME_MAX + 1] = {0};
    char cmd[64 + HOST_NAME_MAX + 1] = {0};
    const char* hostname = hostname_old;

    rv = gethostname(hostname_old, sizeof(hostname_old) - 1);
    if((rv != 0) || (strcmp(hostname_old, "(none)") == 0)) {
        SAH_TRACEZ_WARNING(ME, "setting hostname to \"syslog\" so hostname is resolvable");

        hostname = syslog_dm_get_hostname();
        when_str_empty_trace(hostname, exit, ERROR, "Failed to get hostname from dm");

        rv = sethostname(hostname, strlen(hostname));
        when_failed_trace(rv, exit, ERROR, "Failed to set hostname: %d %s", rv, strerror(errno));
    }

    rv = snprintf(cmd, sizeof(cmd) - 1, "sed -i '1c127.0.0.1 localhost %s' /etc/hosts", hostname);
    when_false_trace(rv > 0 && rv < (int) (sizeof(cmd) - 1), exit, ERROR, "Failed to construct sed command: %d", rv);
    rv = system(cmd);
    when_failed_trace(rv, exit, WARNING, "sed command failed: %d", rv);
exit:
    return;
}

void syslog_start(void) {
    SAH_TRACEZ_IN(ME);

    make_sure_hostname_is_resolvable();

    syslog_controller_load();
    syslog_update();
    SAH_TRACEZ_OUT(ME);
}

void syslog_stop(void) {
    SAH_TRACEZ_IN(ME);
    syslog_controller_unload();
    SAH_TRACEZ_OUT(ME);
}

static int syslog_set_controller_status(UNUSED const char* const function_name,
                                        amxc_var_t* args,
                                        UNUSED amxc_var_t* ret) {
    SAH_TRACEZ_IN(ME);
    free(syslog.status.controller);
    syslog.status.controller = strdup(GET_CHAR(args, NULL));
    syslog_status_update();
    SAH_TRACEZ_OUT(ME);
    return 0;
}

bool syslog_network_is_available(void) {
    return syslog.network_available;
}

static void syslog_network_turned_available(UNUSED const char* const event_name,
                                            UNUSED const amxc_var_t* const event_data,
                                            UNUSED void* const priv) {
    if(!syslog.network_available) {
        SAH_TRACEZ_INFO(ME, "network available");
        netmodel_initialize();
    }
    syslog.network_available = true;

    syslog_update();
}

static void syslog_network_async_wait_till_available(void) {
    amxp_slot_connect(NULL, "wait:done", NULL, syslog_network_turned_available, NULL);
    amxb_wait_for_object("NetModel.Intf.");
}

int syslog_init(void) {
    SAH_TRACEZ_IN(ME);
    int rv = -1;

    rv = amxm_module_register(&syslog.mod, NULL, "tr181");
    when_failed_trace(rv, exit, ERROR, "failed to register syslog as module");
    amxm_module_add_function(syslog.mod, "controller-status", syslog_set_controller_status);
    when_failed_trace(rv, exit, ERROR, "failed to add set controller status syslog function");

    syslog_network_async_wait_till_available();
exit:
    SAH_TRACEZ_OUT(ME);
    return rv;
}

int syslog_teardown(void) {
    SAH_TRACEZ_IN(ME);
    int rv = -1;
    syslog_controller_unload();
    rv = amxm_module_deregister(&syslog.mod);
    when_failed_trace(rv, exit, ERROR, "failed to deregister syslog as module");

    syslog_config_clean();

    if(syslog.network_available) {
        netmodel_cleanup();
    }
    syslog.network_available = false;
exit:
    SAH_TRACEZ_OUT(ME);
    return rv;
}
