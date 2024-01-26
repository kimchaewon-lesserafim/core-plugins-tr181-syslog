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

void syslog_config_remote_populate(FILE* file, const char* id, bool destination) {
    const char* hostname = NULL;
    const char* protocol = NULL;
    uint32_t port = 0;
    const char* ca_dir = NULL;
    const char* key_file = NULL;
    const char* cert_file = NULL;
    amxc_var_t params;
    amxd_object_t* instance = syslog_find_instance("Syslog.Remote.", id);
    amxc_var_init(&params);

    when_null_trace(instance, exit, ERROR, "could not find destination '%s' of type 'Remote'", id);

    amxd_object_get_params(instance, &params, amxd_dm_access_private);
    hostname = GET_CHAR(&params, "HostName");
    protocol = GET_CHAR(&params, "Protocol");
    port = GET_UINT32(&params, "Port");

    when_true_trace(port == 0, exit, ERROR, "Port is 0, should not happen");

    if(destination) {
        when_str_empty(hostname, exit);
    } else {
        if(EMPTY_STRING(hostname)) {
            hostname = "0.0.0.0";
        }
    }

    if((strcmp("tls", protocol) == 0)) {
        ca_dir = GET_CHAR(&params, "caDir");
        key_file = GET_CHAR(&params, "KeyFile");
        cert_file = GET_CHAR(&params, "CertFile");

        if(destination) {
            if(EMPTY_STRING(ca_dir)) {
                SAH_TRACEZ_WARNING(ME, "TLS destination protocol specified but no caDir provided. Falling back to UDP");
                protocol = "udp";
            }
        } else {
            if(EMPTY_STRING(key_file) || EMPTY_STRING(cert_file)) {
                SAH_TRACEZ_WARNING(ME, "TLS source protocol specified but no key or cert provided. Falling back to UDP");
                protocol = "udp";
            }
        }
    }

    fprintf(file, "\tnetwork(\n");
    if(destination) {
        fprintf(file, "\t\t\"%s\"\n", hostname);
    } else {
        fprintf(file, "\t\tip(%s)\n", hostname);
    }
    fprintf(file, "\t\tport(%d)\n", port);
    fprintf(file, "\t\ttransport(\"%s\")\n", protocol);
    if(strcmp("tls", protocol) == 0) {
        fprintf(file, "\t\ttls(\n");
        if(!EMPTY_STRING(ca_dir)) {
            fprintf(file, "\t\t\tca_dir(\"%s\")\n", ca_dir);
        }
        if(!EMPTY_STRING(key_file) && !EMPTY_STRING(cert_file)) {
            fprintf(file, "\t\t\tkey-file(\"%s\")\n", key_file);
            fprintf(file, "\t\t\tcert-file(\"%s\")\n", cert_file);
        }
        if(GET_BOOL(&params, "PeerVerify") == false) {
            fprintf(file, "\t\t\tpeer-verify(optional-untrusted)\n");
        }
        fprintf(file, "\t\t)\n");
    }

exit:
    amxc_var_clean(&params);
}
