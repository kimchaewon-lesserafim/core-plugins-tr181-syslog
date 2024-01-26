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
#include <time.h>
#include <setjmp.h>
#include <stdarg.h>
#include <cmocka.h>
#include <string.h>

#include <amxut/amxut_bus.h>
#include <amxut/amxut_dm.h>

#include "tr181-syslog.h"
#include "tr181-syslog_process.h"

#include "test_defines.h"
#include "test_full.h"
#include "test_utils.h"

#define REMOTE_HOSTNAME "127.0.0.1"
#define REMOTE_SOURCE_PORT 8888
#define REMOTE_DESTINATION_PORT 8889

void test_plugin_enable(UNUSED void** state) {
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    amxut_dm_param_equals_cstring_t("Syslog.", "Status", "Enabled");
    assert_true(syslog_process_is_running());

    test_disable_object(syslog_object);
    amxut_bus_handle_events();
    amxut_dm_param_equals_cstring_t("Syslog.", "Status", "Disabled");
    assert_false(syslog_process_is_running());

    test_enable_object(syslog_object);
    amxut_bus_handle_events();
    amxut_dm_param_equals_cstring_t("Syslog.", "Status", "Enabled");
    assert_true(syslog_process_is_running());
}

void test_add_all_instances(UNUSED void** state) {
    test_add_local("localdst", LOCAL_DESTINATION_FILE, 0, 0);
    test_add_local("localsrc", LOCAL_SOURCE_FILE, 0, 0);

    test_add_remote("remotetcp", "127.0.0.1", 8888, "tcp", "", "", "", false);
    test_add_remote("remoteudp", "127.0.0.1", 8889, "udp", "", "", "", false);
    test_add_remote("remotetls_src", "127.0.0.1", 8890, "tls",
                    CERTIFICATES_LOCATION, CERTIFICATES_LOCATION "/source.key",
                    CERTIFICATES_LOCATION "/source.crt", true);
    test_add_remote("remotetls_dest", "127.0.0.1", 8890, "tls",
                    CERTIFICATES_LOCATION, CERTIFICATES_LOCATION "/destination.key",
                    CERTIFICATES_LOCATION "/destination.crt", true);

    test_add_template("template0", "\"${MESSAGE}\\n\"");

    test_add_filter("filter0", "match(\"in\" value(\"MESSAGE\"))");

    test_add_source("sourcelocal", "local", "localsrc");
    test_add_source("sourcesystem", "system", "");
    test_add_source("sourcetcp", "remote", "remotetcp");
    test_add_source("sourceudp", "remote", "remoteudp");
    test_add_source("sourcetls", "remote", "remotetls_src");

    test_add_destination("destinationlocal", "local", "localdst", "template0", 0);
    test_add_destination("destinationtcp", "remote", "remotetcp", "template0", 0);
    test_add_destination("destinationudp", "remote", "remoteudp", "template0", 0);
    test_add_destination("destinationtls", "remote", "remotetls_dest", "template0", 0);

    test_add_logger("locallocal", false, "sourcelocal", "destinationlocal", "");
    test_add_logger("locallocalfilter", false, "sourcelocal", "destinationlocal", "filter0");
    test_add_logger("systemlocal", false, "sourcesystem", "destinationlocal", "");
    test_add_logger("tcplocal", false, "sourcetcp", "destinationlocal", "");
    test_add_logger("localtcp", false, "sourcelocal", "destinationtcp", "");
    test_add_logger("udplocal", false, "sourceudp", "destinationlocal", "");
    test_add_logger("localudp", false, "sourcelocal", "destinationudp", "");
    test_add_logger("tlslocal", false, "sourcetls", "destinationlocal", "");
    test_add_logger("localtls", false, "sourcelocal", "destinationtls", "");
    amxut_bus_handle_events();
}

void test_plugin_local_logger(UNUSED void** state) {
    char* status = NULL;
    amxd_object_t* logger_instance = NULL;
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    test_write_to_file(LOCAL_SOURCE_FILE, "[level] testing local once\n");

    logger_instance = test_find_instance("Syslog.Logger.", "locallocal");
    assert_non_null(logger_instance);
    test_enable_object(logger_instance);
    amxut_bus_handle_events();

    status = amxd_object_get_value(cstring_t, syslog_object, "Status", NULL);
    assert_non_null(status);
    assert_string_equal("Enabled", status);
    free(status);

    test_wait_for_file_line(LOCAL_DESTINATION_FILE, "testing local once\n", 2000);

    test_write_to_file(LOCAL_SOURCE_FILE, "[level] testing local again\n");
    test_wait_for_file_line(LOCAL_DESTINATION_FILE, "testing local again\n", 2000);

    test_disable_object(logger_instance);
    amxut_bus_handle_events();
    unlink(LOCAL_DESTINATION_FILE);
    unlink(LOCAL_SOURCE_FILE);
}

void test_plugin_local_logger_filter(UNUSED void** state) {
    char* status = NULL;
    amxd_object_t* logger_instance = NULL;
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    test_write_to_file(LOCAL_SOURCE_FILE, "[level] message in\n");

    logger_instance = test_find_instance("Syslog.Logger.", "locallocalfilter");
    assert_non_null(logger_instance);
    test_enable_object(logger_instance);
    amxut_bus_handle_events();

    status = amxd_object_get_value(cstring_t, syslog_object, "Status", NULL);
    assert_non_null(status);
    assert_string_equal("Enabled", status);
    free(status);

    test_wait_for_file_line(LOCAL_DESTINATION_FILE, "message in\n", 2000);
    test_write_to_file(LOCAL_SOURCE_FILE, "[level] message out\n");
    sleep(1);
    test_check_file_last_line(LOCAL_DESTINATION_FILE, "message in\n", 0);

    test_disable_object(logger_instance);
    amxut_bus_handle_events();
    unlink(LOCAL_DESTINATION_FILE);
    unlink(LOCAL_SOURCE_FILE);
}

void test_plugin_local_logger_system(UNUSED void** state) {
    skip_test_if_not_root();

    char* status = NULL;
    amxd_object_t* logger_instance = NULL;
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    logger_instance = test_find_instance("Syslog.Logger.", "systemlocal");
    assert_non_null(logger_instance);
    test_enable_object(logger_instance);
    amxut_bus_handle_events();

    status = amxd_object_get_value(cstring_t, syslog_object, "Status", NULL);
    assert_non_null(status);
    assert_string_equal("Enabled", status);
    free(status);

    /* Can't really push a log here, so we just check that Syslog is not misconfigured. */

    test_disable_object(logger_instance);
    amxut_bus_handle_events();
    unlink(LOCAL_DESTINATION_FILE);
    unlink(LOCAL_SOURCE_FILE);
}

void test_plugin_remote_logger_tcp(UNUSED void** state) {
    char* status = NULL;
    amxd_object_t* logger_instance1 = NULL;
    amxd_object_t* logger_instance2 = NULL;
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    test_write_to_file(LOCAL_SOURCE_FILE, "\n");

    logger_instance1 = test_find_instance("Syslog.Logger.", "localtcp");
    assert_non_null(logger_instance1);
    logger_instance2 = test_find_instance("Syslog.Logger.", "tcplocal");
    assert_non_null(logger_instance2);
    test_enable_object(logger_instance1);
    test_enable_object(logger_instance2);
    amxut_bus_handle_events();

    status = amxd_object_get_value(cstring_t, syslog_object, "Status", NULL);
    assert_non_null(status);
    assert_string_equal("Enabled", status);
    free(status);

    test_write_to_file(LOCAL_SOURCE_FILE, "[level] [level] tcp\n");
    test_wait_for_file_line(LOCAL_DESTINATION_FILE, "tcp\n", 2000);

    test_disable_object(logger_instance1);
    test_disable_object(logger_instance2);
    amxut_bus_handle_events();
    unlink(LOCAL_DESTINATION_FILE);
    unlink(LOCAL_SOURCE_FILE);
}

void test_plugin_remote_logger_udp(UNUSED void** state) {
    amxd_object_t* logger_instance1 = NULL;
    amxd_object_t* logger_instance2 = NULL;
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    test_write_to_file(LOCAL_SOURCE_FILE, "\n");

    logger_instance1 = test_find_instance("Syslog.Logger.", "localudp");
    assert_non_null(logger_instance1);
    logger_instance2 = test_find_instance("Syslog.Logger.", "udplocal");
    assert_non_null(logger_instance2);
    test_enable_object(logger_instance1);
    test_enable_object(logger_instance2);
    amxut_bus_handle_events();

    amxut_dm_param_equals(cstring_t, "Syslog.", "Status", "Enabled");

    test_write_to_file(LOCAL_SOURCE_FILE, "[level] [level] udp\n");
    test_wait_for_file_line(LOCAL_DESTINATION_FILE, "udp\n", 2000);

    test_disable_object(logger_instance1);
    test_disable_object(logger_instance2);
    amxut_bus_handle_events();
    unlink(LOCAL_DESTINATION_FILE);
    unlink(LOCAL_SOURCE_FILE);
}

void test_plugin_remote_logger_tls(UNUSED void** state) {
    amxd_object_t* logger_instance1 = NULL;
    amxd_object_t* logger_instance2 = NULL;
    amxd_object_t* syslog_object = amxd_dm_findf(amxut_bus_dm(), "Syslog.");
    assert_non_null(syslog_object);

    test_write_to_file(LOCAL_SOURCE_FILE, "\n");

    logger_instance1 = test_find_instance("Syslog.Logger.", "localtls");
    assert_non_null(logger_instance1);
    logger_instance2 = test_find_instance("Syslog.Logger.", "tlslocal");
    assert_non_null(logger_instance2);

    test_enable_object(logger_instance2);
    amxut_bus_handle_events();
    test_enable_object(logger_instance1);
    amxut_bus_handle_events();

    amxut_dm_param_equals(cstring_t, "Syslog.", "Status", "Enabled");

    test_write_to_file(LOCAL_SOURCE_FILE, "[level] [level] tls\n");
    test_wait_for_file_line(LOCAL_DESTINATION_FILE, "tls\n", 4000);

    test_disable_object(logger_instance1);
    test_disable_object(logger_instance2);
    amxut_bus_handle_events();
    unlink(LOCAL_DESTINATION_FILE);
    unlink(LOCAL_SOURCE_FILE);
}
