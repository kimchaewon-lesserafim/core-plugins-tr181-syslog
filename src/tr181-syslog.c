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

#include <amxp/amxp.h>
#include <amxp/amxp_signal.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>

#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include "tr181-syslog.h"
#include "tr181-syslog_main.h"
#include "tr181-syslog_dm.h"
#include "tr181-syslog_config.h"
#include "tr181-syslog_process.h"

/*
 * Find an instance matching provided ID, under provided object path (like "Syslog.Remote.").
 * ID may be NULL, in which case NULL is returned.
 */
amxd_object_t* syslog_find_instance(const char* object_path, const char* id) {
    amxd_object_t* result = NULL;
    when_null_trace(object_path, exit, ERROR, "Provided object path is NULL");
    when_null_trace(id, exit, WARNING, "Provided ID is NULL, aborting");

    result = amxd_dm_findf(syslog_get_dm(), "%s.[Alias == '%s']", object_path, id);
exit:
    if(result == NULL) {
        SAH_TRACEZ_WARNING(ME, "Instance not found for '%s' with ID '%s'", object_path, id);
    }
    return result;
}

static bool syslog_get_enable(void) {
    bool enable = false;
    amxd_object_t* syslog_object = NULL;

    syslog_object = amxd_dm_findf(syslog_get_dm(), "Syslog.");
    when_null_trace(syslog_object, exit, ERROR, "Could not get Syslog object");

    enable = amxd_object_get_bool(syslog_object, "Enable", NULL);

exit:
    return enable;
}

static void syslog_set_status(syslog_status_t status) {
    amxd_trans_t trans;
    amxd_status_t res = amxd_status_unknown_error;
    const char* status_str = NULL;

    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);

    res = amxd_trans_select_pathf(&trans, "Syslog.");
    when_failed_trace(res, exit, ERROR, "failed(%d) to select Syslog.", res);

    switch(status) {
    case syslog_status_enabled:
        status_str = "Enabled";
        break;
    case syslog_status_disabled:
        status_str = "Disabled";
        break;
    case syslog_status_error:
        status_str = "Error";
        break;
    case syslog_status_error_misconfigured:
        status_str = "Error_Misconfigured";
        break;
    default:
        SAH_TRACEZ_ERROR(ME, "Status not supported, aborting status update");
        goto exit;
    }
    res = amxd_trans_set_value(cstring_t, &trans, "Status", status_str);
    when_failed_trace(res, exit, ERROR, "failed(%d) to set status change: %s", res, status_str);

    res = amxd_trans_apply(&trans, syslog_get_dm());
    when_failed_trace(res, exit, ERROR, "failed(%d) to apply status change: %s", res, status_str);
exit:
    amxd_trans_clean(&trans);
    return;
}

static void syslog_update_status(void) {
    syslog_status_t status = syslog_status_error;
    when_false_status(syslog_get_enable(), exit, status = syslog_status_disabled);
    when_false_status(syslog_config_is_configured(), exit, status = syslog_status_error_misconfigured);
    status = syslog_process_get_status();
exit:
    syslog_set_status(status);
}

static void syslog_update_config(void) {
    when_false_trace(syslog_config_populate(syslog_config.staging),
                     exit, ERROR, "failed to create tmp config file: %s", syslog_config.staging);
    when_failed_trace(syslog_process_validate_config(syslog_config.staging),
                      exit, ERROR, "validate tmp syslog config failed: %s", syslog_config.staging);
    when_false_trace(syslog_config_commit(syslog_config.staging, syslog_config.file),
                     exit, ERROR, "failed to commit config %s to %s", syslog_config.staging, syslog_config.file);
exit:
    return;
}

void syslog_update(void) {
    SAH_TRACEZ_IN(ME);
    syslog_update_config();

    if(!syslog_get_enable()) {
        when_failed_trace(syslog_process_stop(),
                          exit, ERROR, "failed to stop syslog-ng process");
    } else if(syslog_process_is_running()) {
        when_failed_trace(syslog_process_reload(),
                          exit, ERROR, "failed to reload config: %s", syslog_config.file);
    } else {
        when_failed_trace(syslog_process_start(),
                          exit, ERROR, "failed to start syslog-ng process");
    }
exit:
    syslog_update_status();
    SAH_TRACEZ_OUT(ME);
    return;
}

int syslog_init(void) {
    syslog_dm_emit_changed();
    return 0;
}

int syslog_teardown(void) {
    return syslog_process_stop();
}
