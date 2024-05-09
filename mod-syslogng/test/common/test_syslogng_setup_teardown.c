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
#include <sys/stat.h>
#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>
#include <string.h>

#include <amxc/amxc.h>
#include <amxc/amxc_macros.h>

#include <amxut/amxut_bus.h>

#include "mod_syslogng.h"
#include "mod_syslogng_config.h"
#include "mod_syslogng_process.h"

#include "test_syslogng_defines.h"
#include "test_syslogng_setup_teardown.h"

typedef struct {
    syslogng_process_cmd_t* cmd;
    syslogng_process_cmd_t args;
    ssize_t args_offset;
} test_syslogng_cmd_modifier_t;
test_syslogng_cmd_modifier_t test_cmd_main = {
    .cmd = &syslogng_process.main.cmd,
    .args = {
        "--no-caps",
        "--persist-file=" TEST_CONFIG_BASE_PATH ".persist",
        "--control=" TEST_CONFIG_BASE_PATH ".ctl",
        "-p", TEST_CONFIG_BASE_PATH ".pid",
        NULL
    },
    .args_offset = -1,
};
test_syslogng_cmd_modifier_t test_cmd_ctl = {
    .cmd = &syslogng_process.ctl.cmd,
    .args = {
        "--control=" TEST_CONFIG_BASE_PATH ".ctl",
        NULL
    },
    .args_offset = -1,
};
test_syslogng_cmd_modifier_t test_cmd_validate = {
    .cmd = &syslogng_process.validate.cmd,
    .args = {
        "--no-caps",
        NULL
    },
    .args_offset = -1,
};

static void copy_file(const char* source, const char* target) {
    FILE* source_file = NULL;
    FILE* target_file = NULL;
    int c;

    source_file = fopen(source, "r");
    target_file = fopen(target, "w");
    assert_non_null(source_file);
    assert_non_null(target_file);

    while((c = fgetc(source_file)) != EOF) {
        fputc(c, target_file);
    }

    fclose(source_file);
    fclose(target_file);
}

static void test_setup_syslogng_test_dir(void) {
    int mkdir_result = mkdir(CERTIFICATES_LOCATION, S_IRWXU);
    if(mkdir_result && (errno != EEXIST)) {
        assert_non_null(1);     /* Real error */
    }

    assert_int_equal(system("cp -d ../../../test/common/certificates/*.0 "CERTIFICATES_LOCATION "/"), 0);
    copy_file("../../../test/common/certificates/ca.pem", CERTIFICATES_LOCATION "/ca.pem");
    copy_file("../../../test/common/certificates/source.crt", CERTIFICATES_LOCATION "/source.crt");
    copy_file("../../../test/common/certificates/source.key", CERTIFICATES_LOCATION "/source.key");
    copy_file("../../../test/common/certificates/destination.crt", CERTIFICATES_LOCATION "/destination.crt");
    copy_file("../../../test/common/certificates/destination.key", CERTIFICATES_LOCATION "/destination.key");
}

static void test_setup_syslogng_config(void) {
    assert_true(snprintf(syslogng_config.file, sizeof(syslogng_config.file), "%s",
                         TEST_CONFIG_BASE_PATH ".conf") > 0);
    assert_true(snprintf(syslogng_config.inc_dir, sizeof(syslogng_config.inc_dir), "%s",
                         TEST_CONFIG_BASE_PATH ".d") > 0);
    assert_true(snprintf(syslogng_config.staging, sizeof(syslogng_config.staging), "%s",
                         TEST_CONFIG_BASE_PATH ".tmp.conf") > 0);

    syslogng_config.version = (syslogng_version_t) { // syslog-ng version of amxdev
        .major = 3,
        .minor = 28,
    };
}

static void calculate_original_cmd_offset(syslogng_process_cmd_t* cmd, ssize_t* offset) {
    if(*offset >= 0) {
        return;
    }
    for(ssize_t i = 0; (i + 1) < SYSLOG_PROCESS_CMD_LEN; i++) {
        *offset = i;
        if((*cmd)[i] == NULL) {
            break;
        }
    }
}

static void append_process_command_args(test_syslogng_cmd_modifier_t* modifier) {
    syslogng_process_cmd_t* cmd = modifier->cmd;
    const syslogng_process_cmd_t* args = &modifier->args;
    ssize_t* offset = &modifier->args_offset;

    calculate_original_cmd_offset(cmd, offset);
    for(size_t i = 0; (*offset + i + 1) < SYSLOG_PROCESS_CMD_LEN; i++) {
        (*cmd)[*offset + i] = (*args)[i];
        if((*args)[i] == NULL) {
            break;
        }
    }
    (*cmd)[SYSLOG_PROCESS_CMD_LEN - 1] = NULL;
}

static void test_setup_syslogng_proc_cmds(void) {
    append_process_command_args(&test_cmd_main);
    append_process_command_args(&test_cmd_ctl);
    append_process_command_args(&test_cmd_validate);
}

int test_setup(UNUSED void** state) {
    test_setup_syslogng_test_dir();
    test_setup_syslogng_config();
    test_setup_syslogng_proc_cmds();

    amxut_bus_setup(NULL);
    sahTraceSetLevel(TRACE_LEVEL_CALLSTACK);
    sahTraceAddZone(TRACE_LEVEL_CALLSTACK, "syslog");
    sahTraceAddZone(TRACE_LEVEL_CALLSTACK, "syslogng");
    sahTraceAddZone(TRACE_LEVEL_CALLSTACK, "sub-syslogng");

    return 0;
}

int test_teardown(UNUSED void** state) {
    syslogng_stop();
    amxut_bus_teardown(NULL);
    return 0;
}
