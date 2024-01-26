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

#include <stdlib.h>
#include <stdio.h>
#include <sys/stat.h>
#include <errno.h>
#include <string.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>

#include <amxc/amxc.h>
#include <amxp/amxp.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_transaction.h>

#include <amxut/amxut_bus.h>
#include <amxut/amxut_dm.h>
#include <amxut/amxut_macros.h>

#include "../mocks/mock.h"
#include "test_defines.h"
#include "test_setup_teardown.h"

#include "tr181-syslog.h"
#include "tr181-syslog_dm.h"
#include "tr181-syslog_process.h"
#include "tr181-syslog_main.h"
#include "tr181-syslog_config.h"

static syslog_process_cmd_t main_args = {
    "--no-caps",
    "--persist-file=" TEST_CONFIG_BASE_PATH ".persist",
    "--control=" TEST_CONFIG_BASE_PATH ".ctl",
    "-p", TEST_CONFIG_BASE_PATH ".pid",
    NULL
};
static syslog_process_cmd_t ctl_args = {
    "--control=" TEST_CONFIG_BASE_PATH ".ctl",
    NULL
};
static syslog_process_cmd_t validate_args = {
    "--no-caps",
    NULL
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

static void test_setup_syslogng() {
    int mkdir_result = mkdir(CERTIFICATES_LOCATION, S_IRWXU);
    if(mkdir_result && (errno != EEXIST)) {
        assert_non_null(1);     /* Real error */
    }

    assert_int_equal(system("cp -d ../common/certificates/*.0 "CERTIFICATES_LOCATION "/"), 0);
    copy_file("../common/certificates/ca.pem", CERTIFICATES_LOCATION "/ca.pem");
    copy_file("../common/certificates/source.crt", CERTIFICATES_LOCATION "/source.crt");
    copy_file("../common/certificates/source.key", CERTIFICATES_LOCATION "/source.key");
    copy_file("../common/certificates/destination.crt", CERTIFICATES_LOCATION "/destination.crt");
    copy_file("../common/certificates/destination.key", CERTIFICATES_LOCATION "/destination.key");
}

static void append_process_command_args(syslog_process_cmd_t* cmd, const syslog_process_cmd_t* args, size_t offset) {
    size_t i;
    for(i = 0; ((i + offset - 1) < SYSLOG_PROCESS_CMD_LEN) && ((*args)[i]) != NULL; i++) {
        (*cmd)[i + offset] = (*args)[i];
    }
    (*cmd)[i + offset] = NULL;
}

static void test_setup_syslog_proc_cmds(void) {
    append_process_command_args(&syslog_process.main.cmd, &main_args, 4);
    append_process_command_args(&syslog_process.ctl.cmd, &ctl_args, 2);
    append_process_command_args(&syslog_process.validate.cmd, &validate_args, 4);
}

int test_setup(UNUSED void** state) {
    amxut_bus_setup(NULL);
    sahTraceSetLevel(TRACE_LEVEL_CALLSTACK);
    sahTraceAddZone(TRACE_LEVEL_CALLSTACK, "syslog");

    syslog_config_set_base(TEST_CONFIG_BASE_PATH);
    syslog_config.version = (syslog_config_version_t) { // syslog-ng version of amxdev
        .major = 3,
        .minor = 28,
    };
    test_setup_syslog_proc_cmds();

    /* Create drop in folder in right place, and include it from default config file. */
    test_setup_syslogng();

    amxut_resolve_function("print_event", _print_event);
    amxut_resolve_function("syslog_changed", _syslog_changed);
    amxut_resolve_function("syslog_update_config", _syslog_update_config);

    amxut_dm_load_odl("../odl/tr181-syslog.odl");

    assert_int_equal(_syslog_main(AMXO_START, amxut_bus_dm(), amxut_bus_parser()), 0);
    amxut_bus_handle_events();

    assert_true(syslog_process_is_running());
    return 0;
}

int test_teardown(UNUSED void** state) {
    amxut_bus_handle_events();
    assert_int_equal(_syslog_main(AMXO_STOP, amxut_bus_dm(), amxut_bus_parser()), 0);
    amxut_bus_teardown(NULL);
    assert_false(syslog_process_is_running());
    return 0;
}
