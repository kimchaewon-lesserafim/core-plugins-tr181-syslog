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

#include "mod_syslogng_config.h"


typedef struct {
    bool enabled;
    const char* cert;
    const char* key;
    const char* dir;
    amxc_string_t* key_builder;
} syslogng_network_tls_certificate_t;

typedef struct {
    bool enabled;
    syslogng_network_tls_certificate_t certificate;
    const char* ca_dir;
    bool peer_verify;
} syslogng_network_tls_t;

static syslogng_network_tls_t tls_zeroed;

static bool syslogng_network_tls_certificate_set_key(syslogng_network_tls_t* tls) {
    bool rv = false;
    int replacements = 0;

    amxc_string_new(&tls->certificate.key_builder, 0);
    amxc_string_set(tls->certificate.key_builder, tls->certificate.cert);

    replacements = amxc_string_replace(tls->certificate.key_builder, ".crt", ".key", 2);
    when_false_trace(replacements == 1, exit, ERROR, "Not a know extension to replace: %s %d", tls->certificate.cert, replacements);

    tls->certificate.key = amxc_string_get(tls->certificate.key_builder, 0);
    rv = true;
exit:
    return rv;
}

static bool syslogng_network_tls_certificate_parse(amxc_var_t* certificate, syslogng_network_tls_t* tls) {
    bool rv = false;
    tls->certificate.enabled = GET_BOOL(certificate, "enabled");
    tls->certificate.dir = GET_CHAR(certificate, "dir");
    tls->certificate.cert = GET_CHAR(certificate, "file");

    when_false_status(tls->certificate.enabled, exit, rv = true);

    when_str_empty_trace(tls->certificate.dir, exit, ERROR, "Missing certificate dir");
    when_str_empty_trace(tls->certificate.cert, exit, ERROR, "Missing certificate file");

    when_false_trace(syslogng_network_tls_certificate_set_key(tls),
                     exit, ERROR, "Failed to interpret key from certificate file");
    when_str_empty_trace(tls->certificate.key, exit, ERROR, "Missing certificate key file");

    rv = true;
exit:
    return rv;
}

static bool syslogng_network_tls_parse(amxc_var_t* network, syslogng_network_tls_t* tls) {
    bool rv = false;
    amxc_var_t* network_tls = GET_ARG(network, "tls");
    amxc_var_t* peer_verify = NULL;
    amxc_var_t* certificate = NULL;
    amxc_var_t* ca_certificate = NULL;

    when_null_trace(network_tls, exit, ERROR, "Missing \"tls\" var");

    peer_verify = GET_ARG(network_tls, "verify");
    if(peer_verify != NULL) {
        tls->peer_verify = GET_BOOL(peer_verify, NULL);
    }

    certificate = GET_ARG(network_tls, "certificate");
    if(certificate != NULL) {
        when_false_trace(syslogng_network_tls_certificate_parse(certificate, tls), exit, ERROR, "Failed to parse TLS certificate");
    }

    ca_certificate = GET_ARG(network_tls, "ca_certificate");
    if(ca_certificate != NULL) {
        tls->ca_dir = GET_CHAR(ca_certificate, "dir");
    }

    rv = true;
exit:
    return rv;
}

static void syslogng_network_tls_populate(syslogng_network_tls_t* tls, FILE* file) {
    fprintf(file, "\t\ttls(\n");
    if(!EMPTY_STRING(tls->ca_dir)) {
        fprintf(file, "\t\t\tca_dir(\"%s\")\n", tls->ca_dir);
    }
    if(!EMPTY_STRING(tls->certificate.cert) && !EMPTY_STRING(tls->certificate.key)) {
        fprintf(file, "\t\t\tcert-file(\"%s/%s\")\n", tls->certificate.dir, tls->certificate.cert);
        fprintf(file, "\t\t\tkey-file(\"%s/%s\")\n", tls->certificate.dir, tls->certificate.key);
    }
    if(!tls->peer_verify) {
        fprintf(file, "\t\t\tpeer-verify(no)\n");
    }
    fprintf(file, "\t\t)\n");
}

static void syslogng_network_tls_clean(syslogng_network_tls_t* tls) {
    if(tls->certificate.key_builder != NULL) {
        amxc_string_delete(&tls->certificate.key_builder);
    }
}

bool syslogng_network_populate(amxc_var_t* network, bool destination, FILE* file) {
    bool rv = false;
    const char* addr = GET_CHAR(network, "address");
    const char* interface = GETP_CHAR(network, "interface.name");
    const char* protocol = GET_CHAR(network, "protocol");
    uint32_t port = GET_UINT32(network, "port");
    syslogng_network_tls_t tls = tls_zeroed;

    if(destination) {
        when_str_empty(addr, exit);
    }
    rv = true;

    tls.enabled = strcmp("TLS", protocol) == 0;
    if(tls.enabled) {
        when_false_trace(syslogng_network_tls_parse(network, &tls), exit, ERROR, "Failed to parse TLS");
    }

    fprintf(file, "\tnetwork(\n");
    if(destination) {
        fprintf(file, "\t\t\"%s\"\n", addr);
    } else if(!EMPTY_STRING(interface)) {
        fprintf(file, "\t\tinterface(%s)\n", interface);
    } else if(!EMPTY_STRING(addr)) {
        fprintf(file, "\t\tip(%s)\n", addr);
    } else {
        fprintf(file, "\t\tip(0.0.0.0)\n");
    }
    fprintf(file, "\t\tport(%d)\n", port);
    fprintf(file, "\t\ttransport(\"%s\")\n", protocol);
    if(tls.enabled) {
        syslogng_network_tls_populate(&tls, file);
    }

exit:
    syslogng_network_tls_clean(&tls);
    return rv;
}
