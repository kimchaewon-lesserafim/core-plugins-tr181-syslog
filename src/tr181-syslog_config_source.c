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
#include "tr181-syslog_config_source.h"

typedef enum {
    SOURCE_TYPE_LOCAL,
    SOURCE_TYPE_REMOTE,
    SOURCE_TYPE_SYSTEM,
    SOURCE_TYPE_KERNEL,
} syslog_config_source_type_t;

typedef struct {
    amxc_var_t params;
    const char* id;
    syslog_config_source_type_t type;
    const char* type_id;
} syslog_config_source_t;
syslog_config_source_t syslog_config_source_init;


static void syslog_config_source_populate_system(FILE* file) {
    fprintf(file,
            "\tsystem();\n"
            "\tinternal(\n");
}

static void syslog_config_source_populate_kernel(FILE* file) {
    fprintf(file,
            "\tfile(\"/proc/kmsg\" program_override(\"kernel\")\n");
}

static bool syslog_config_source_from_instance(amxd_object_t* instance, syslog_config_source_t* source) {
    bool rv = false;
    const char* type = NULL;

    when_null(source, exit);
    amxd_object_get_params(instance, &source->params, amxd_dm_access_private);

    source->id = GET_CHAR(&source->params, "Alias");
    when_str_empty(source->id, exit);

    type = GET_CHAR(&source->params, "Type");
    when_str_empty(type, exit);
    if(strcmp(type, "local") == 0) {
        source->type = SOURCE_TYPE_LOCAL;
    } else if(strcmp(type, "remote") == 0) {
        source->type = SOURCE_TYPE_REMOTE;
    } else if(strcmp(type, "system") == 0) {
        source->type = SOURCE_TYPE_SYSTEM;
    } else if(strcmp(type, "kernel") == 0) {
        source->type = SOURCE_TYPE_KERNEL;
    } else {
        SAH_TRACEZ_ERROR(ME, "source %s has an unsupported type '%s'", source->id, type);
        goto exit;
    }

    source->type_id = GET_CHAR(&source->params, "TypeID");

    rv = true;
exit:
    return rv;
}

void syslog_config_source_populate(FILE* fp, amxd_object_t* instance) {
    syslog_config_source_t source = syslog_config_source_init;
    amxc_var_init(&source.params);

    when_false(syslog_config_source_from_instance(instance, &source), exit);
    SAH_TRACEZ_INFO(ME, "Adding source: %s|%d|%s", source.id, source.type, source.type_id);

    fprintf(fp, "\n"
            "source s_%s {\n", source.id);
    switch(source.type) {
    case SOURCE_TYPE_LOCAL:
        syslog_config_local_populate(fp, source.type_id);
        break;
    case SOURCE_TYPE_REMOTE:
        syslog_config_remote_populate(fp, source.type_id, false);
        break;
    case SOURCE_TYPE_SYSTEM:
        syslog_config_source_populate_system(fp);
        break;
    case SOURCE_TYPE_KERNEL:
        syslog_config_source_populate_kernel(fp);
        break;
    }
    fprintf(fp, "\t);\n"
            "};\n");
exit:
    amxc_var_clean(&source.params);
    return;
}
