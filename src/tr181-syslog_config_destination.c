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
#include "tr181-syslog_config_remote.h"
#include "tr181-syslog_config_local.h"
#include "tr181-syslog_config_destination.h"

// TODO: is that really a good idea ?
#define MQTT_PROGRAM "pcb_app -n slng_mqtt -f /usr/lib/syslog-ng_mqtt/syslog-ng_mqtt.so"

typedef enum {
    DESTINATION_TYPE_LOCAL,
    DESTINATION_TYPE_REMOTE,
    DESTINATION_TYPE_MQTT,
} syslog_config_destination_type_t;

typedef struct {
    amxc_var_t params;
    const char* id;
    syslog_config_destination_type_t type;
    const char* type_id;
    const char* template;
    uint32_t suppress;
} syslog_config_destination_t;
syslog_config_destination_t syslog_config_destination_init;

static void syslog_config_destination_populate_mqtt(FILE* file, UNUSED const char* id) {
    /* TODO: it is clear from how little information is here, that our MQTT syslog client
     * uses the DeviceMgmt DM params to decide how (topic) and where (server) to send the logging
     * This will need to be adjusted to use the new Syslog DM, especially if we want to use multiple of them
     *
     * NOT needed for first test release
     */
    fprintf(file, "\tprogram(\"%s\" ", MQTT_PROGRAM);
}

static bool syslog_config_destination_from_object(amxd_object_t* object, syslog_config_destination_t* destination) {
    bool rv = false;
    const char* type = NULL;

    when_null(destination, exit);
    amxd_object_get_params(object, &destination->params, amxd_dm_access_private);

    destination->id = GET_CHAR(&destination->params, "Alias");
    when_str_empty_trace(destination->id, exit, WARNING, "A destination is lacking ID");

    type = GET_CHAR(&destination->params, "Type");
    when_str_empty_trace(type, exit, WARNING, "Destination %s is lacking type", destination->id);
    if(strcmp(type, "local") == 0) {
        destination->type = DESTINATION_TYPE_LOCAL;
    } else if(strcmp(type, "remote") == 0) {
        destination->type = DESTINATION_TYPE_REMOTE;
    } else if(strcmp(type, "mqtt") == 0) {
        destination->type = DESTINATION_TYPE_MQTT;
    } else {
        SAH_TRACEZ_ERROR(ME, "destination %s has an unsupported type '%s'", destination->id, type);
        goto exit;
    }

    destination->type_id = GET_CHAR(&destination->params, "TypeID");
    destination->template = GET_CHAR(&destination->params, "Template");
    destination->suppress = GET_UINT32(&destination->params, "SuppressTime");

    rv = true;
exit:
    return rv;
}

void syslog_config_destination_populate(FILE* fp, amxd_object_t* instance) {
    syslog_config_destination_t destination = syslog_config_destination_init;
    amxc_var_init(&(destination.params));

    when_false_trace(syslog_config_destination_from_object(instance, &destination), exit,
                     INFO, "ignoring destination: %s", destination.id);
    SAH_TRACEZ_INFO(ME, "Adding destination: %s|%d|%s", destination.id, destination.type, destination.type_id);

    fprintf(fp, "\ndestination d_%s {\n", destination.id);
    switch(destination.type) {
    case DESTINATION_TYPE_REMOTE:
        syslog_config_remote_populate(fp, destination.type_id, true);
        break;
    case DESTINATION_TYPE_LOCAL:
        syslog_config_local_populate(fp, destination.type_id);
        break;
    case DESTINATION_TYPE_MQTT:
        syslog_config_destination_populate_mqtt(fp, destination.type_id);
        break;
    }
    if(!EMPTY_STRING(destination.template)) {
        fprintf(fp, "\t\ttemplate(t_%s)\n", destination.template);
    }
    if(destination.suppress > 0) {
        fprintf(fp, "\t\tsuppress(%d)\n", destination.suppress);
    }
    fprintf(fp,
            "\t);\n"
            "};\n");
exit:
    amxc_var_clean(&destination.params);
    return;
}
