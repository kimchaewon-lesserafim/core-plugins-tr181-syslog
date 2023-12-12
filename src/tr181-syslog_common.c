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

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tr181-syslog.h"
#include "tr181-syslog_common.h"
#include <amxd/amxd_transaction.h>

#define FILE_PATH_MAXLENGTH 256
#define FILE_PATH "/etc/syslog-ng.d"
#define FILE_NAME "tr181-syslog.conf"

// TODO: is that really a good idea ?
#define MQTT_PROGRAM "pcb_app -n slng_mqtt -f /usr/lib/syslog-ng_mqtt/syslog-ng_mqtt.so"


/**********************************************
    COMMON
**********************************************/

/*
 * Find an instance matching provided ID, under provided object path (like "Syslog.Remote.").
 * ID may be NULL, in which case NULL is returned.
 */
static amxd_object_t* syslog_find_instance(const char* object_path, const char* id) {
    const char* currentID;
    amxd_object_t* result = NULL;
    amxd_object_t* object = amxd_dm_findf(syslog_get_dm(), "%s", object_path);
    when_null_trace(object, exit, ERROR, "Could not get DM object with path %s", object_path);
    when_null_trace(id, exit, WARNING, "Provided ID is NULL, aborting");

    amxd_object_for_each(instance, it, object) {
        amxc_var_t params;
        amxc_var_init(&params);
        amxd_object_t* instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(instance, next, ERROR, "Instance is NULL, should not happen");
        amxd_object_get_params(instance, &params, amxd_dm_access_private);
        currentID = GET_CHAR(&params, "Alias");
        if((currentID != NULL) && (strcmp(id, currentID) == 0)) {
            result = instance;
        }
next:
        amxc_var_clean(&params);
        if(result != NULL) {
            SAH_TRACEZ_INFO(ME, "Instance found for '%s' with ID '%s'", object_path, id);
            goto exit;
        }
    }
exit:
    if(result == NULL) {
        SAH_TRACEZ_INFO(ME, "Instance not found for '%s' with ID '%s'", object_path, id);
    }
    return result;
}

/**********************************************
    FILTERS
**********************************************/

static void syslog_config_write_filters(FILE* config_file) {
    amxd_object_t* filter_object = amxd_dm_findf(syslog_get_dm(), "Syslog.Filter.");
    when_null_trace(filter_object, exit, ERROR, "Could not get Syslog.Filter object");

    amxd_object_for_each(instance, it, filter_object) {
        const char* id = NULL;
        const char* pattern = NULL;
        amxc_var_t params;
        amxc_var_init(&params);
        amxd_object_t* filter_instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(filter_instance, next, ERROR, "Instance is NULL, should not happen");
        amxd_object_get_params(filter_instance, &params, amxd_dm_access_private);
        id = GET_CHAR(&params, "Alias");
        pattern = GET_CHAR(&params, "Pattern");
        if((id != NULL) && (*id != '\0') && (pattern != NULL) && (*pattern != '\0')) {
            fprintf(config_file, "\nfilter f_%s { %s; };\n", id, pattern);
        }
next:
        amxc_var_clean(&params);
    }

exit:
    return;
}

/**********************************************
    TEMPLATES
**********************************************/

static void syslog_config_write_templates(FILE* config_file) {
    amxd_object_t* template_object = amxd_dm_findf(syslog_get_dm(), "Syslog.Template.");
    when_null_trace(template_object, exit, ERROR, "Could not get Syslog.Template object");

    amxd_object_for_each(instance, it, template_object) {
        const char* id = NULL;
        const char* pattern = NULL;
        amxc_var_t params;
        amxc_var_init(&params);
        amxd_object_t* template_instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(template_instance, next, ERROR, "Instance is NULL, should not happen");
        amxd_object_get_params(template_instance, &params, amxd_dm_access_private);
        id = GET_CHAR(&params, "Alias");
        pattern = GET_CHAR(&params, "Pattern");
        if((id != NULL) && (*id != '\0') && (pattern != NULL) && (*pattern != '\0')) {
            fprintf(config_file, "\ntemplate t_%s { template(%s); template-escape(no); };\n", id, pattern);
        }
next:
        amxc_var_clean(&params);
    }

exit:
    return;
}

/**********************************************
    SOURCES
**********************************************/

typedef void (* write_source_callback_t)(amxd_object_t* instance, const char* id, FILE* file);

static void syslog_config_write_source_local(amxd_object_t* instance, const char* id, FILE* file) {
    char* filepath = amxd_object_get_cstring_t(instance, "FilePath", NULL);

    if((filepath != NULL) && (*filepath != '\0')) {
        fprintf(file, "\nsource s_%s { \n file(\"%s\");\n};\n", id, filepath);
    }
    free(filepath);
}

static void syslog_config_write_source_remote(amxd_object_t* instance, const char* id, FILE* file) {
    const char* hostname = NULL;
    const char* protocol = NULL;
    uint32_t port = 0;
    amxc_var_t params;
    amxc_var_init(&params);
    amxd_object_get_params(instance, &params, amxd_dm_access_private);

    hostname = GET_CHAR(&params, "HostName");
    protocol = GET_CHAR(&params, "Protocol");
    port = GET_UINT32(&params, "Port");
    when_null_trace(protocol, exit, ERROR, "Protocol is NULL, should not happen");

    if((hostname == NULL) || (*hostname == '\0')) {
        hostname = "0.0.0.0";
    }

    fprintf(file, "\nsource s_%s {\n", id);
    if(strcmp("udp", protocol) == 0) {
        fprintf(file, "  udp(ip(%s) port(%u)", hostname, port);
    } else if(strcmp("tcp", protocol) == 0) {
        fprintf(file, "  tcp(ip(%s) port(%u)", hostname, port);
    } else if(strcmp("tls", protocol) == 0) {
        const char* key_file = GET_CHAR(&params, "KeyFile");
        const char* cert_file = GET_CHAR(&params, "CertFile");
        if(key_file && *key_file && cert_file && *cert_file) {
            bool verify = GET_BOOL(&params, "PeerVerify");
            fprintf(file, " network(ip(%s) port(%u)", hostname, port);
            fprintf(file, " transport(\"%s\")\n", protocol);
            fprintf(file, " tls(\n");
            fprintf(file, "   key-file(\"%s\")\n", key_file);
            fprintf(file, "   cert-file(\"%s\")\n", cert_file);
            if(!verify) {
                fprintf(file, "   peer-verify(optional-untrusted)\n");
            }
            fprintf(file, " )\n");
        } else {
            SAH_TRACEZ_WARNING(ME, "TLS destination protocol specified but no KeyFile or CertFile provided. Falling back to UDP");
            fprintf(file, "  udp(ip(%s) port(%u)", hostname, port);
        }
    }
    fprintf(file, ");\n};\n");

exit:
    amxc_var_clean(&params);
}

static void syslog_config_write_source(const char* id, const char* type, const char* type_id,
                                       FILE* config_file) {
    const char* object_path = NULL;
    write_source_callback_t callback = NULL;

    if(strcmp("system", type) == 0) {
        fprintf(config_file, "\nsource s_%s {\n  system();\n  internal();\n};\n", id);
    } else if(strcmp(type, "remote") == 0) {
        object_path = "Syslog.Remote.";
        callback = &syslog_config_write_source_remote;
    } else if(strcmp(type, "local") == 0) {
        object_path = "Syslog.Local.";
        callback = &syslog_config_write_source_local;
    } else {
        SAH_TRACEZ_ERROR(ME, "Unsupported type '%s', aborting", type);
        goto exit;
    }

    if((object_path != NULL) && callback) {
        amxd_object_t* instance = syslog_find_instance(object_path, type_id);
        when_null_trace(instance, exit, ERROR, "Could not find instance with ID %s", type_id);
        (*callback)(instance, id, config_file);
    }
exit:
    return;
}

static void syslog_config_write_sources(FILE* config_file) {
    amxd_object_t* source_object = amxd_dm_findf(syslog_get_dm(), "Syslog.Source.");
    when_null_trace(source_object, exit, ERROR, "Could not get Syslog.Source object");

    amxd_object_for_each(instance, it, source_object) {
        const char* id = NULL;
        const char* type = NULL;
        const char* type_id = NULL;
        amxc_var_t params;
        amxc_var_init(&params);
        amxd_object_t* source_instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(source_instance, next, ERROR, "Instance is NULL, should not happen");

        amxd_object_get_params(source_instance, &params, amxd_dm_access_private);
        id = GET_CHAR(&params, "Alias");
        type = GET_CHAR(&params, "Type");
        type_id = GET_CHAR(&params, "TypeID");

        if((id != NULL) && (*id != '\0') && (type != NULL) && (*type != '\0')) {
            syslog_config_write_source(id, type, type_id, config_file);
        }
next:
        amxc_var_clean(&params);
    }
exit:
    return;
}

/**********************************************
    DESTINATIONS
**********************************************/

typedef void (* write_destination_callback_t)(amxd_object_t* instance, const char* id,
                                              const char* template, uint32_t suppress, FILE* file);

static void syslog_config_write_destination_remote(amxd_object_t* instance, const char* id,
                                                   const char* template, uint32_t suppress, FILE* file) {
    const char* hostname = NULL;
    const char* protocol = NULL;
    const char* ca_dir = NULL;
    uint32_t port = 0;
    amxc_var_t params;
    amxc_var_init(&params);
    amxd_object_get_params(instance, &params, amxd_dm_access_private);

    hostname = GET_CHAR(&params, "HostName");
    protocol = GET_CHAR(&params, "Protocol");
    ca_dir = GET_CHAR(&params, "caDir");
    port = GET_UINT32(&params, "Port");

    if((hostname != NULL) && (*hostname != '\0')) {
        fprintf(file, "\ndestination d_%s {\n", id);

        if(strcmp("udp", protocol) == 0) {
            fprintf(file, "\nudp(\"%s\" port(%d)", hostname, port);
        } else if(strcmp("tcp", protocol) == 0) {
            fprintf(file, "\ntcp(\"%s\" port(%d)", hostname, port);
        } else if(strcmp("tls", protocol) == 0) {
            fprintf(file, "\tnetwork(\"%s\"", hostname);
            fprintf(file, " port(%d) flags(no-multi-line)", port);
            if((ca_dir != NULL) && *ca_dir) {
                const char* key_file = GET_CHAR(&params, "KeyFile");
                const char* cert_file = GET_CHAR(&params, "CertFile");
                bool verify = GET_BOOL(&params, "PeerVerify");

                fprintf(file, " transport(\"%s\")\n", protocol);
                fprintf(file, " tls(\n");
                fprintf(file, "   ca_dir(\"%s\")\n", ca_dir);
                if((key_file != NULL) && *key_file && (cert_file != NULL) && *cert_file) {
                    fprintf(file, "   key-file(\"%s\")\n", key_file);
                    fprintf(file, "   cert-file(\"%s\")\n", cert_file);
                }
                if(verify == false) {
                    fprintf(file, "   peer-verify(optional-untrusted)\n");
                }
                fprintf(file, " )\n");
            } else {
                SAH_TRACEZ_WARNING(ME, "TLS destination protocol specified but no caDir provided. Falling back to UDP");
                fprintf(file, " transport(\"udp\")");
            }
        }

        if((template != NULL) && (*template != '\0')) {
            fprintf(file, " template(t_%s)", template);
        }
        if(suppress > 0) {
            fprintf(file, " suppress(%d)", suppress);
        }
        fprintf(file, ");\n};\n");
    }

    amxc_var_clean(&params);
}

static void syslog_config_write_destination_local(amxd_object_t* instance, const char* id,
                                                  const char* template, uint32_t suppress, FILE* file) {
    const char* filepath = NULL;
    amxc_var_t params;
    amxc_var_init(&params);
    amxd_object_get_params(instance, &params, amxd_dm_access_private);

    filepath = GET_CHAR(&params, "FilePath");

    if((filepath != NULL) && (*filepath != '\0')) {
        fprintf(file, "\ndestination d_%s {\n", id);
        fprintf(file, "\tfile(\"%s\"", filepath);
        if((template != NULL) && (*template != '\0')) {
            fprintf(file, " template(t_%s)", template);
        }
        if(suppress > 0) {
            fprintf(file, " suppress(%d)", suppress);
        }
        fprintf(file, ");\n};\n");
    } else {
        SAH_TRACEZ_ERROR(ME, "Error loading file path for local destination '%s'", filepath);
    }

    amxc_var_clean(&params);
}

static void syslog_config_write_destination_mqtt(amxd_object_t* instance UNUSED, const char* id,
                                                 const char* template, uint32_t suppress, FILE* file) {
    /* TODO: it is clear from how little information is here, that our MQTT syslog client
     * uses the DeviceMgmt DM params to decide how (topic) and where (server) to send the logging
     * This will need to be adjusted to use the new Syslog DM, especially if we want to use multiple of them
     *
     * NOT needed for first test release
     */
    fprintf(file, "\ndestination d_%s {\n", id);
    fprintf(file, "program(\"%s\" ", MQTT_PROGRAM);
    if((template != NULL) && (*template != '\0')) {
        fprintf(file, " template(t_%s)", template);
    }
    if(suppress > 0) {
        fprintf(file, " suppress(%d)", suppress);
    }
    fprintf(file, ");\n};\n");
}

static void syslog_config_write_destination(const char* id, const char* type, const char* type_id,
                                            const char* template, uint32_t suppress, FILE* config_file) {
    const char* object_path = NULL;
    write_destination_callback_t callback = NULL;

    if(strcmp(type, "remote") == 0) {
        object_path = "Syslog.Remote.";
        callback = &syslog_config_write_destination_remote;
    } else if(strcmp(type, "local") == 0) {
        object_path = "Syslog.Local.";
        callback = &syslog_config_write_destination_local;
    } else if(strcmp(type, "mqtt") == 0) {
        object_path = "Syslog.MQTT.";
        callback = &syslog_config_write_destination_mqtt;
    }
    when_null_trace(object_path, exit, ERROR, "unsupported destination type '%s'", type);

    if((object_path != NULL) && (callback != NULL)) {
        amxd_object_t* instance = syslog_find_instance(object_path, type_id);
        when_null_trace(instance, exit, ERROR, "could not find destination '%s' of type '%s'", type_id, type);
        (*callback)(instance, id, template, suppress, config_file);
    }
exit:
    return;
}

static void syslog_config_write_destinations(FILE* config_file) {
    amxd_object_t* destination_object = amxd_dm_findf(syslog_get_dm(), "Syslog.Destination.");
    when_null_trace(destination_object, exit, ERROR, "Could not get Syslog.Destination object");

    amxd_object_for_each(instance, it, destination_object) {
        const char* id = NULL;
        const char* type = NULL;
        const char* type_id = NULL;
        const char* template = NULL;
        uint32_t suppress = 0;
        amxc_var_t params;
        amxc_var_init(&params);
        amxd_object_t* destination_instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(destination_instance, next, ERROR, "Instance is NULL, should not happen");

        amxd_object_get_params(destination_instance, &params, amxd_dm_access_private);
        id = GET_CHAR(&params, "Alias");
        type = GET_CHAR(&params, "Type");
        type_id = GET_CHAR(&params, "TypeID");
        template = GET_CHAR(&params, "Template");
        suppress = GET_UINT32(&params, "SuppressTime");

        if((id != NULL) && (*id != '\0') && (type != NULL) && (*type != '\0')) {
            syslog_config_write_destination(id, type, type_id, template, suppress, config_file);
        } else {
            SAH_TRACEZ_WARNING(ME, "A destination is lacking ID or type");
        }
next:
        amxc_var_clean(&params);
    }
exit:
    return;
}

/**********************************************
    LOGGERS
**********************************************/

static void syslog_config_write_logger_type(const amxc_var_t* list, const char* object_type_path,
                                            const char* pattern, const char* prepend, FILE* config_file) {
    amxc_var_t local_list;
    amxc_var_init(&local_list);
    amxc_var_convert(&local_list, list, AMXC_VAR_ID_LIST);

    amxc_var_for_each(instance_id_var, &local_list) {
        const char* instance_id = GET_CHAR(instance_id_var, NULL);
        SAH_TRACEZ_INFO(ME, "Adding component to logger: type '%s' with ID '%s'", pattern, instance_id);
        amxd_object_t* instance = syslog_find_instance(object_type_path, instance_id);
        if(instance != NULL) {
            fprintf(config_file, "  %s(%s_%s);\n", pattern, prepend, instance_id);
        } else {
            SAH_TRACEZ_WARNING(ME, "Instance type '%s' ID '%s' could not be found", object_type_path, instance_id);
        }
    }
    amxc_var_clean(&local_list);
}

static void syslog_config_write_logger(const amxc_var_t* sources, const amxc_var_t* destinations,
                                       const amxc_var_t* filters, FILE* config_file) {
    fprintf(config_file, "\nlog {\n");
    syslog_config_write_logger_type(sources, "Syslog.Source.", "source", "s", config_file);
    syslog_config_write_logger_type(filters, "Syslog.Filter.", "filter", "f", config_file);
    syslog_config_write_logger_type(destinations, "Syslog.Destination.", "destination", "d", config_file);
    fprintf(config_file, "};\n");
}

static void syslog_config_write_loggers(FILE* config_file) {
    amxd_object_t* logger_object = amxd_dm_findf(syslog_get_dm(), "Syslog.Logger.");
    when_null_trace(logger_object, exit, ERROR, "Could not get Syslog.Logger object");

    amxd_object_for_each(instance, it, logger_object) {
        bool enable = false;
        amxd_object_t* logger_instance = amxc_container_of(it, amxd_object_t, it);
        when_null_trace(logger_instance, next, ERROR, "Instance is NULL, should not happen");
        enable = amxd_object_get_bool(logger_instance, "Enable", NULL);
        if(enable) {
            const amxc_var_t* sources = amxd_object_get_param_value(logger_instance, "Sources");
            const amxc_var_t* destinations = amxd_object_get_param_value(logger_instance, "Destinations");
            const amxc_var_t* filters = amxd_object_get_param_value(logger_instance, "Filters");
            if((sources != NULL) && (destinations != NULL)) {
                syslog_config_write_logger(sources, destinations, filters, config_file);
            }
        }
next:
        continue;
    }
exit:
    return;
}


/**********************************************
    MAIN
**********************************************/

static void syslog_config_get_path(char* filepath) {
    sprintf(filepath, "%s/%s", FILE_PATH, FILE_NAME);
}

bool syslog_get_enable(void) {
    bool enable = false;
    amxd_object_t* syslog_object = NULL;

    syslog_object = amxd_dm_findf(syslog_get_dm(), "Syslog.");
    when_null_trace(syslog_object, exit, ERROR, "Could not get Syslog.Logger object");

    enable = amxd_object_get_bool(syslog_object, "Enable", NULL);

exit:
    return enable;
}

void syslog_set_status(syslog_status_t status) {
    amxd_trans_t trans;
    amxd_object_t* syslog_object = NULL;
    const char* status_string = NULL;

    syslog_object = amxd_dm_findf(syslog_get_dm(), "Syslog.");
    when_null_trace(syslog_object, exit, ERROR, "Could not get Syslog.Logger object");

    switch(status) {
    case syslog_status_enabled:
        status_string = "Enabled";
        break;
    case syslog_status_disabled:
        status_string = "Disabled";
        break;
    case syslog_status_error:
        status_string = "Error";
        break;
    case syslog_status_error_misconfigured:
        status_string = "Error_Misconfigured";
        break;
    default:
        SAH_TRACEZ_ERROR(ME, "Status not supported, aborting status update");
        goto exit;
    }

    amxd_trans_init(&trans);
    amxd_trans_set_attr(&trans, amxd_tattr_change_ro, true);
    amxd_trans_select_object(&trans, syslog_object);
    amxd_trans_set_value(cstring_t, &trans, "Status", status_string);
    amxd_trans_apply(&trans, syslog_get_dm());
    amxd_trans_clean(&trans);

exit:
    return;
}

bool syslog_config_populate(void) {
    bool result = false;
    FILE* config_file = NULL;
    char config_file_path[FILE_PATH_MAXLENGTH] = {'\0'};
    char tmp_config_file_path[FILE_PATH_MAXLENGTH + 4] = {'\0'};

    SAH_TRACEZ_INFO(ME, "Syslog configuration regeneration requested");

    syslog_config_get_path(config_file_path);
    sprintf(tmp_config_file_path, "%s.tmp", config_file_path);

    config_file = fopen(tmp_config_file_path, "w");
    when_null_trace(config_file, exit, ERROR, "Could not open config file '%s'", tmp_config_file_path);

    syslog_config_write_filters(config_file);
    syslog_config_write_templates(config_file);
    syslog_config_write_sources(config_file);
    syslog_config_write_destinations(config_file);
    syslog_config_write_loggers(config_file);
    fclose(config_file);
    if(rename(tmp_config_file_path, config_file_path) == -1) {
        SAH_TRACEZ_ERROR(ME, "rename(%s, %s) failed: %s", tmp_config_file_path, config_file_path, strerror(errno));
        goto exit;
    }

    result = true;
exit:
    return result;
}

void syslog_config_commit(void) {
    syslog_status_t status = syslog_status_disabled;
    bool enabled = syslog_get_enable();
    int result = system("/etc/init.d/syslog-ng reload");
    if(result != 0) {
        SAH_TRACEZ_ERROR(ME, "syslog-ng reload failed with error code %d", result);
    }

    if(enabled) {
        status = (result != 0) ? syslog_status_error_misconfigured : syslog_status_enabled;
    }
    syslog_set_status(status);
}

