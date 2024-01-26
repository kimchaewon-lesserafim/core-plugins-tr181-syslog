/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2022 SoftAtHome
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

#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "tr181-syslog.h"
#include "tr181-syslog_main.h"
#include "tr181-syslog_process.h"
#include "tr181-syslog_config_logger.h"
#include "tr181-syslog_config_destination.h"
#include "tr181-syslog_config_source.h"
#include "tr181-syslog_config_template.h"
#include "tr181-syslog_config_filter.h"
#include "tr181-syslog_config.h"

#define SYSLOG_CONFIG_BASE "/etc/syslog-ng"

syslog_config_t syslog_config = {
    .file = SYSLOG_CONFIG_BASE ".conf",
    .inc_dir = SYSLOG_CONFIG_BASE ".d",
    .staging = SYSLOG_CONFIG_BASE ".tmp.conf",
    .version = {
        .major = 4,
        .minor = 4,
    },
};

syslog_config_instances_t syslog_config_instances[] = {
    {.path = "Syslog.Filter.", &syslog_config_filter_populate},
    {.path = "Syslog.Template.", &syslog_config_template_populate},
    {.path = "Syslog.Source.", &syslog_config_source_populate},
    {.path = "Syslog.Destination.", &syslog_config_destination_populate},
    {.path = "Syslog.Logger.", &syslog_config_logger_populate},
    {0},
};

void syslog_config_set_base(const char* base) {
    strcpy(syslog_config.file, base);
    strcat(syslog_config.file, ".conf");

    strcpy(syslog_config.inc_dir, base);
    strcat(syslog_config.inc_dir, ".d");

    strcpy(syslog_config.staging, base);
    strcat(syslog_config.staging, ".tmp.conf");
}

static int syslog_config_populate_header(FILE* fp) {
    return fprintf(fp,
                   "#############################################\n"
                   "# tr181-syslog generated syslog-ng.conf file\n"
                   "#############################################\n"
                   "\n"
                   "@version: %d.%d\n"
                   "@include \"scl.conf\"\n"  // SCL: syslog configuration library (include extra functionality)
                   "\n"
                   "options {\n"
                   "\tchain_hostnames(no);\n"   // Enable or disable the chained hostname format.
                   "\tcreate_dirs(yes);\n"
                   "\tkeep_hostname(yes);\n"    // Enable or disable hostname rewriting."
                   "\tlog_fifo_size(256);\n"    // The number of messages that the output queue can store."
                   "\tlog_msg_size(1024);\n"    // Maximum length of a message in bytes."
                   "\tflush_lines(0);\n"        // How many lines are flushed to a destination at a time."
                   "\tuse_fqdn(no);\n"          // Add Fully Qualified Domain Name instead of short hostname."
                   "\t%s;\n"                    // The period between two STATS messages (sent by syslog-ng, containing statistics about dropped logs) in seconds."
                   "\ttime-zone(\"+00:00\");\n" // By default log everything in UTC (instead of local timezone)
                   "\tsend-time-zone(\"+00:00\");\n"
                   "\trecv-time-zone(\"+00:00\");\n"
                   "};\n"
                   "\n",
                   syslog_config.version.major,
                   syslog_config.version.minor,
                   syslog_config.version.major >= 4 ? "stats(freq(0))" : "stats_freq(0)"
                   );
}

static void syslog_config_populate_instances(FILE* fp, const char* path, syslog_config_instance_populate_t populate) {
    amxd_object_t* instances = amxd_dm_findf(syslog_get_dm(), "%s", path);
    when_null_trace(instances, exit, ERROR, "Could not get %s object", path);

    amxd_object_for_each(instance, it, instances) {
        amxd_object_t* instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(instance, next, ERROR, "Instance is NULL, should not happen");

        populate(fp, instance);
next:
        continue;
    }
exit:
    return;
}

static int syslog_config_populate_footer(FILE* fp) {
    return fprintf(fp,
                   "\n"
                   "@include \"%s\"\n", syslog_config.inc_dir);
}

bool syslog_config_populate(const char* file) {
    bool result = false;
    FILE* fp = NULL;

    syslog_config.configured = false;

    fp = fopen(file, "w");
    when_null_trace(fp, exit, ERROR, "Could not open config file '%s' for writing", file);

    when_false_trace(syslog_config_populate_header(fp) > 0,
                     exit, ERROR, "Failed to write config header to %s", file);

    for(syslog_config_instances_t* p = syslog_config_instances; p->path != NULL; p++) {
        syslog_config_populate_instances(fp, p->path, *p->populate);
    }

    when_false_trace(syslog_config_populate_footer(fp) > 0,
                     exit, ERROR, "Failed to write config footer to %s", file);

    result = true;
exit:
    if(fp != NULL) {
        fclose(fp);
    }
    return result;
}

bool syslog_config_commit(const char* src, const char* dst) {
    bool result = false;
    when_false_trace(rename(src, dst) != -1,
                     exit, ERROR, "rename(%s, %s) failed: %s", src, dst, strerror(errno));
    syslog_config.configured = true;
    result = true;
exit:
    return result;
}

bool syslog_config_is_configured(void) {
    return syslog_config.configured;
}
