/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2023 SoftAtHome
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

#include "../mocks/mock.h"
#include "test_utils.h"

#include "tr181-syslog.h"
#include "tr181-syslog_dm.h"

#define SYSLOGNG_DEFAULT_CONFIG_FILE "/etc/syslog-ng/syslog-ng.conf"
#define SYSLOGNG_DROPIN_FOLDER "/etc/syslog-ng.d"

static const char* odl_defs = "../../odl/tr181-syslog_definition.odl";

static amxd_dm_t dm;
static amxo_parser_t parser;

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
    FILE* syslogng_config_file = NULL;

    int mkdir_result = mkdir(SYSLOGNG_DROPIN_FOLDER, S_IRWXU);
    if(mkdir_result) {
        if(errno == EEXIST) {
            return;             /* Already ran this setup in another test */
        } else {
            assert_non_null(1); /* Real error */
        }
    }

    mkdir_result = mkdir(CERTIFICATES_LOCATION, S_IRWXU);
    if(mkdir_result && (errno != EEXIST)) {
        assert_non_null(1);     /* Real error */
    }

    copy_file("../test_utils/certificates/ca.crt", CERTIFICATES_LOCATION "/ca.pem");
    copy_file("../test_utils/certificates/side1.crt", CERTIFICATES_LOCATION "/side1.crt");
    copy_file("../test_utils/certificates/side1.key", CERTIFICATES_LOCATION "/side1.key");
    copy_file("../test_utils/certificates/side2.crt", CERTIFICATES_LOCATION "/side2.crt");
    copy_file("../test_utils/certificates/side2.key", CERTIFICATES_LOCATION "/side2.key");

    syslogng_config_file = fopen(SYSLOGNG_DEFAULT_CONFIG_FILE, "a");
    assert_non_null(syslogng_config_file);
    fprintf(syslogng_config_file, "\n@include \"/etc/syslog-ng.d/\"\n");
    fclose(syslogng_config_file);
}

int test_setup(UNUSED void** state) {
    amxd_object_t* root_obj = NULL;

    /* Create dropin folder in right place, and include it from default config file. */
    test_setup_syslogng();

    assert_int_equal(amxd_dm_init(&dm), amxd_status_ok);
    assert_int_equal(amxo_parser_init(&parser), 0);

    root_obj = amxd_dm_get_root(&dm);
    assert_non_null(root_obj);

    assert_int_equal(amxo_resolver_ftab_add(&parser, "syslog_toggle", AMXO_FUNC(_syslog_toggle)), 0);
    assert_int_equal(amxo_resolver_ftab_add(&parser, "syslog_update_config", AMXO_FUNC(_syslog_update_config)), 0);

    assert_int_equal(amxo_parser_parse_file(&parser, odl_defs, root_obj), 0);

    assert_int_equal(_syslog_main(0, &dm, &parser), 0);

    test_handle_events();

    return 0;
}

int test_teardown(UNUSED void** state) {
    _syslog_main(1, &dm, &parser);
    amxo_parser_clean(&parser);
    amxd_dm_clean(&dm);
    return 0;
}

amxd_dm_t* test_get_dm(void) {
    return &dm;
}

amxo_parser_t* test_get_parser(void) {
    return &parser;
}

void test_handle_events(void) {
    printf("Handling events ");
    while(amxp_signal_read() == 0) {
        printf(".");
    }
    printf("\n");
}

amxd_object_t* test_find_instance(const char* object_path, const char* id) {
    amxc_var_t params;
    const char* currentID;
    amxd_object_t* result = NULL;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "%s", object_path);
    assert_non_null(object);
    amxd_object_for_each(instance, it, object) {
        amxc_var_init(&params);
        amxd_object_t* instance = amxc_container_of(it, amxd_object_t, it);
        assert_non_null(instance);
        amxd_object_get_params(instance, &params, amxd_dm_access_private);
        currentID = GET_CHAR(&params, "Alias");
        if(currentID && (strcmp(id, currentID) == 0)) {
            result = instance;
        }
        amxc_var_clean(&params);
        if(result) {
            goto exit;
        }
    }
exit:
    return result;
}

static void test_toggle_object(bool enable, amxd_object_t* object) {
    amxd_trans_t trans;
    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&trans, object);
    amxd_trans_set_value(bool, &trans, "Enable", enable);
    amxd_trans_apply(&trans, test_get_dm());
    amxd_trans_clean(&trans);
}

void test_enable_object(amxd_object_t* object) {
    test_toggle_object(true, object);
}

void test_disable_object(amxd_object_t* object) {
    test_toggle_object(false, object);
}

void test_add_destination(const char* id, const char* type, const char* type_id,
                          const char* template_id, uint32_t suppress) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Destination.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(cstring_t, &trans, "Type", type);
    amxd_trans_set_value(cstring_t, &trans, "TypeID", type_id);
    amxd_trans_set_value(cstring_t, &trans, "Template", template_id);
    amxd_trans_set_value(uint32_t, &trans, "SuppressTime", suppress);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_add_filter(const char* id, const char* pattern) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Filter.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(cstring_t, &trans, "Pattern", pattern);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_add_local(const char* id, const char* file_path, uint32_t max_filesize,
                    uint32_t number_of_files) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Local.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(cstring_t, &trans, "FilePath", file_path);
    amxd_trans_set_value(uint32_t, &trans, "MaxFileSize", max_filesize);
    amxd_trans_set_value(uint32_t, &trans, "NumberOfFiles", number_of_files);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_add_logger(const char* id, bool enable, const char* sources, const char* destinations,
                     const char* filters) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Logger.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(bool, &trans, "Enable", enable);
    amxd_trans_set_value(cstring_t, &trans, "Sources", sources);
    amxd_trans_set_value(cstring_t, &trans, "Destinations", destinations);
    amxd_trans_set_value(cstring_t, &trans, "Filters", filters);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_add_remote(const char* id, const char* hostname, uint32_t port,
                     const char* protocol, const char* ca_dir, const char* key_file,
                     const char* cert_file, bool verify) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Remote.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(cstring_t, &trans, "HostName", hostname);
    amxd_trans_set_value(uint32_t, &trans, "Port", port);
    amxd_trans_set_value(cstring_t, &trans, "Protocol", protocol);
    amxd_trans_set_value(cstring_t, &trans, "caDir", ca_dir);
    amxd_trans_set_value(cstring_t, &trans, "KeyFile", key_file);
    amxd_trans_set_value(cstring_t, &trans, "CertFile", cert_file);
    amxd_trans_set_value(bool, &trans, "PeerVerify", verify);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_add_source(const char* id, const char* type, const char* type_id) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Source.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(cstring_t, &trans, "Type", type);
    amxd_trans_set_value(cstring_t, &trans, "TypeID", type_id);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_add_template(const char* id, const char* pattern) {
    amxd_trans_t trans;
    amxd_object_t* object = amxd_dm_findf(test_get_dm(), "Syslog.Template.");
    assert_non_null(object);

    amxd_trans_init(&trans);
    amxd_trans_select_object(&trans, object);
    amxd_trans_add_inst(&trans, 0, id);
    amxd_trans_set_value(cstring_t, &trans, "Alias", id);
    amxd_trans_set_value(cstring_t, &trans, "Pattern", pattern);

    assert_int_equal(amxd_trans_apply(&trans, test_get_dm()), 0);
    amxd_trans_clean(&trans);
}

void test_write_to_file(const char* file_path, const char* text) {
    FILE* file = fopen(file_path, "a");
    assert_non_null(file);
    fprintf(file, "%s", text);
    fclose(file);
}

void test_check_file_last_line(const char* file_path, const char* expected_text,
                               int skip_characters) {
    size_t buffer_length = 1024;
    char* buffer = calloc(1, buffer_length);
    char* line = NULL;

    FILE* file = fopen(file_path, "r");
    assert_non_null(file);

    while((getline(&buffer, &buffer_length, file)) != -1) {
    }
    line = buffer + skip_characters;
    assert_int_equal(strncmp(expected_text, line, buffer_length - skip_characters), 0);
    free(buffer);
    fclose(file);
}
