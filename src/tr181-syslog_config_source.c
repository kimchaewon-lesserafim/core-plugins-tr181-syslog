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
#include <amxc/amxc_macros.h>

#include <amxp/amxp.h>
#include <amxp/amxp_signal.h>

#include <amxd/amxd_dm.h>
#include <amxd/amxd_object.h>
#include <amxd/amxd_path.h>

#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include "tr181-syslog.h"
#include "tr181-syslog_main.h"
#include "tr181-syslog_config.h"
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

#define HAS_PREFIX(str, prefix) (strncmp(str, prefix, strlen(prefix)) == 0)

static amxc_var_t* add_source_endpoint(const char* type, amxc_var_t* endpoints) {
    SAH_TRACEZ_IN(ME);
    amxc_var_t* endpoint = amxc_var_add_new(endpoints);
    amxc_var_set_type(endpoint, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, endpoint, "type", type);
    SAH_TRACEZ_OUT(ME);
    return endpoint;
}

static bool network_interface_bus_lookup(const char* if_path, amxc_var_t* out) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    int res = 0;
    amxb_bus_ctx_t* bus_ctx = NULL;
    char* path_root = NULL;
    amxd_path_t path;
    amxd_path_init(&path, if_path);
    path_root = amxd_path_get_first(&path, false);

    bus_ctx = amxb_be_who_has(path_root);
    when_null_trace(bus_ctx, exit, WARNING, "bus ctx not available yet of %s", path_root);

    res = amxb_get(bus_ctx, if_path, 5, out, 5);
    when_failed_trace(res, exit, ERROR, "Failed to acquire network interface: %s", if_path);

    rv = true;
exit:
    free(path_root);
    amxd_path_clean(&path);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static bool network_ip_interface_lookup(const char* if_path, amxc_var_t* interface) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    const char* if_name = NULL;
    amxc_var_t* res = NULL;
    amxc_var_t get;

    amxc_var_init(&get);

    when_false(network_interface_bus_lookup(if_path, &get), exit);

    res = amxc_var_get_first(&get);
    when_null(res, exit);

    amxc_var_for_each(object, res) {
        const char* key = amxc_var_key(object);
        if(strcmp(key, if_path) == 0) {
            if_name = GET_CHAR(object, "Name");
            continue;
        }
    }
    when_str_empty_trace(if_name, exit, ERROR, "interface %s has no Name", if_path);
    amxc_var_add_key(cstring_t, interface, "name", if_name);

    rv = true;
exit:
    amxc_var_clean(&get);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static bool network_logical_interface_lookup(const char* if_path, amxc_var_t* interface) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    const char* ip_if_path = NULL;
    amxc_var_t* res = NULL;
    amxc_var_t get;

    amxc_var_init(&get);

    when_false(network_interface_bus_lookup(if_path, &get), exit);

    res = amxc_var_get_first(&get);
    when_null(res, exit);

    amxc_var_for_each(object, res) {
        const char* key = amxc_var_key(object);
        if(strcmp(key, if_path) == 0) {
            ip_if_path = GET_CHAR(object, "LowerLayers");
            if(!EMPTY_STRING(ip_if_path)) {
                break;
            }
        }
    }

    when_str_empty_trace(ip_if_path, exit, ERROR, "Failed to lookup logical interface %s", if_path);

    rv = network_ip_interface_lookup(ip_if_path, interface);
exit:
    amxc_var_clean(&get);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static bool network_interface_lookup(const char* if_path, amxc_var_t* interface) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    amxc_string_t ip_if_path;
    amxc_string_init(&ip_if_path, 0);

    if(HAS_PREFIX(if_path, "Device.Logical.") || HAS_PREFIX(if_path, "Logical.")) {
        rv = network_logical_interface_lookup(if_path, interface);
    } else {
        rv = network_ip_interface_lookup(if_path, interface);
    }

    if(!rv) {
        syslog_try_delayed_device_reconnect();
    }
    amxc_string_clean(&ip_if_path);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static bool add_source_network_endpoint(amxd_object_t* network, const char* src_id, amxc_var_t* endpoints) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    const char* interface_path = GET_CHAR(amxd_object_get_param_value(network, "Interface"), NULL);
    const char* protocol = GET_CHAR(amxd_object_get_param_value(network, "Protocol"), NULL);
    uint16_t port = amxd_object_get_uint16_t(network, "Port", NULL);
    amxc_var_t* endpoint = NULL;
    amxc_var_t interface;
    amxc_var_init(&interface);
    amxc_var_set_type(&interface, AMXC_VAR_ID_HTABLE);

    when_str_empty_trace(interface_path, exit, ERROR, "source %s network missing interface", src_id);
    when_str_empty_trace(protocol, exit, ERROR, "source %s network missing protocol", src_id);

    when_false_trace(network_interface_lookup(interface_path, &interface), exit,
                     WARNING, "failed to parse interface %s", interface_path);

    endpoint = add_source_endpoint("network", endpoints);
    amxc_var_add_key(bool, endpoint, "type", "network");
    amxc_var_set_key(endpoint, "interface", &interface, AMXC_VAR_FLAG_COPY);
    amxc_var_add_key(uint16_t, endpoint, "port", port);
    amxc_var_add_key(cstring_t, endpoint, "protocol", protocol);

    rv = true;
exit:
    amxc_var_clean(&interface);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static bool syslog_config_source_parse_instance_endpoints(amxd_object_t* src_inst, const char* src_id, amxc_var_t* endpoints) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    bool kernel = amxd_object_get_bool(src_inst, "KernelMessages", NULL);
    bool system = amxd_object_get_bool(src_inst, "SystemMessages", NULL);
    amxd_object_t* network = amxd_object_get_child(src_inst, "Network");

    when_null_trace(network, exit, ERROR, "source %s missing network template", src_id);
    rv = true;

    if(kernel) {
        add_source_endpoint("kernel", endpoints);
    }
    if(system) {
        add_source_endpoint("system", endpoints);
    }
    if(amxd_object_get_bool(network, "Enable", NULL)) {
        add_source_network_endpoint(network, src_id, endpoints);
    }
exit:
    SAH_TRACEZ_OUT(ME);
    return rv;
}

static bool syslog_config_source_parse_instance(amxd_object_t* src_inst, amxc_var_t* config_sources) {
    SAH_TRACEZ_IN(ME);
    bool rv = false;
    const char* id = NULL;
    const char* severity = NULL;
    const char* facility = NULL;
    amxc_var_t* endpoints;
    amxc_var_t source;

    amxc_var_init(&source);
    amxc_var_set_type(&source, AMXC_VAR_ID_HTABLE);

    id = GET_CHAR(amxd_object_get_param_value(src_inst, "Alias"), NULL);
    when_str_empty_trace(id, exit, ERROR, "source has no Id/Alias");

    severity = GET_CHAR(amxd_object_get_param_value(src_inst, "Severity"), NULL);
    when_str_empty_trace(severity, exit, ERROR, "source %s Severity empty", id);
    amxc_var_add_key(cstring_t, &source, "severity", severity);

    facility = GET_CHAR(amxd_object_get_param_value(src_inst, "FacilityLevel"), NULL);
    when_str_empty_trace(facility, exit, ERROR, "source %s FacilityLevel empty", id);
    amxc_var_add_key(cstring_t, &source, "facility", facility);

    endpoints = amxc_var_add_new_key(&source, "endpoints");
    amxc_var_set_type(endpoints, AMXC_VAR_ID_LIST);
    when_false(syslog_config_source_parse_instance_endpoints(src_inst, id, endpoints), exit);

    amxc_var_set_key(config_sources, id, &source, AMXC_VAR_FLAG_COPY);
    rv = true;
exit:
    amxc_var_clean(&source);
    SAH_TRACEZ_OUT(ME);
    return rv;
}

bool syslog_config_source_parse(amxc_var_t* config) {
    SAH_TRACEZ_IN(ME);
    bool res = false;
    amxc_var_t* sources = amxc_var_add_new_key(config, "sources");
    amxc_var_set_type(sources, AMXC_VAR_ID_HTABLE);

    res = syslog_config_parse_instances("Source", syslog_config_source_parse_instance, sources);
    SAH_TRACEZ_OUT(ME);
    return res;
}
