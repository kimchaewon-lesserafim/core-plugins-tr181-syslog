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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include "tr181-syslog.h"
#include "tr181-syslog_main.h"
#include "tr181-syslog_config.h"
#include "tr181-syslog_process.h"

#include <amxp/amxp_subproc.h>

#define PROC_ZONE "subproc"

#define SYSLOG_PROC_CTL_TIMEOUT (10 * 1000)
#define SYSLOG_PROC_VALIDATE_TIMEOUT (10 * 1000)

syslog_process_t syslog_process = {
    .main = {
        .cmd = {
            (char*) SYSLOG_PROC_BIN,
            (char*) "--foreground",           // run in foreground
            (char*) "-f", syslog_config.file, // config file
            NULL
        },
    },
    .ctl = {
        .cmd = {
            (char*) SYSLOG_PROC_CTL, // Syslog control binary
            (char*) "reload",        // control command
            NULL
        },
        .timeout = SYSLOG_PROC_CTL_TIMEOUT,
    },
    .validate = {
        .cmd = {
            (char*) SYSLOG_PROC_BIN,
            (char*) "--syntax-only",  // syntax only: validate/dry-run config
            (char*) "-f", (char*) "", // config file
            (char*) "--stderr",       // redirect validation logs to stderr instead of syslog
            NULL
        },
        .timeout = SYSLOG_PROC_VALIDATE_TIMEOUT,
    },
    .status = syslog_status_disabled,
};

static void syslog_process_stopped(UNUSED const char* const sig_name,
                                   UNUSED const amxc_var_t* const data,
                                   UNUSED void* const priv);

static void trace_cmd(syslog_process_cmd_t* cmd, int rv) {
    ssize_t len = 256 - 1;
    char str[256] = {0};

    for(size_t i = 0; i < 20 && (*cmd)[i] != NULL; i++) {
        if(i != 0) {
            strncat(str, " ", len);
            len--;
        }
        if(len <= 0) {
            break;
        }
        strncat(str, (*cmd)[i], len);
        len -= strlen((*cmd)[i]);
        if(len <= 0) {
            break;
        }
    }
    SAH_TRACEZ_INFO(PROC_ZONE, "cmd: %s (%d)", str, rv);
}

static void subproc_read_fd(const char* origin, int fd) {
    char buf[512] = {0};
    FILE* fp = fdopen(fd, "r");
    when_null_trace(fp, exit, ERROR, "failed to open %s", origin);

    while(fgets(buf, sizeof(buf), fp) != NULL) {
        size_t len = strlen(buf);
        if(len == 0) {
            continue;
        }
        if(buf[len - 1] == '\n') {
            buf[len - 1] = '\0'; // ignore terminating newline
        }
        if(strstr(buf, "Error while JIT compiling regular expression") != NULL) {
            // This log was spammy at boot so moved it down to info level
            SAH_TRACEZ_INFO(PROC_ZONE, "sub %s: %s", origin, buf);
            continue;
        }
        SAH_TRACEZ_ERROR(PROC_ZONE, "sub %s: %s", origin, buf);
    }
exit:
    fclose(fp);
}

static void subproc_reader_cb(int fd, void* priv) {
    subproc_read_fd((const char*) priv, fd);
}

static int subproc_add_fd_reader(const char* origin, int fd) {
    int res = amxo_connection_add(syslog_get_parser(), fd, subproc_reader_cb, NULL, AMXO_CUSTOM, (void*) origin);
    when_failed_trace(res, exit, ERROR, "Failed to add reader for %s: %d %d", origin, res, fd);
exit:
    return res;
}

static void syslog_process_clean(void) {
    when_null_trace(syslog_process.main.proc, exit, WARNING, "syslog not started (ignore)");

    amxp_slot_disconnect(amxp_subproc_get_sigmngr(syslog_process.main.proc), "stop", syslog_process_stopped);

    subproc_read_fd("syslog-ng stderr", syslog_process.main.fd.err);
    subproc_read_fd("syslog-ng stdout", syslog_process.main.fd.out);

    amxo_connection_remove(syslog_get_parser(), syslog_process.main.fd.err);
    amxo_connection_remove(syslog_get_parser(), syslog_process.main.fd.out);

    amxp_subproc_delete(&syslog_process.main.proc);
    syslog_process.main.proc = NULL;
exit:
    return;
}

static void syslog_process_stopped(UNUSED const char* const sig_name,
                                   UNUSED const amxc_var_t* const data,
                                   UNUSED void* const priv) {
    if(syslog_process.status != syslog_status_disabled) {
        SAH_TRACEZ_ERROR(ME, "Syslog-ng stopped");
        syslog_process.status = syslog_status_error;
    } else {
        SAH_TRACEZ_INFO(ME, "Syslog-ng stopped");
    }
    syslog_process_clean();
}

int syslog_process_stop(void) {
    int res = 0;

    when_null_trace(syslog_process.main.proc, exit, WARNING, "syslog not started (ignore)");

    when_false_trace(syslog_process_is_running(), exit, WARNING, "syslog already stopped (ignore)");
    SAH_TRACEZ_WARNING(ME, "Stopping syslog");

    res = amxp_subproc_kill(syslog_process.main.proc, SIGTERM);
    if(res != 0) {
        SAH_TRACEZ_ERROR(ME, "Failed to terminate syslog %d", res);
    }
    res = amxp_subproc_wait(syslog_process.main.proc, 1000);
    when_true(res == 0, exit);

    res = amxp_subproc_kill(syslog_process.main.proc, SIGKILL);
    when_failed_trace(res, exit, ERROR, "Failed to kill syslog %d", res);
exit:
    syslog_process.status = syslog_status_disabled;
    return res;
}

int syslog_process_start(void) {
    int res = 0;

    when_not_null_trace(syslog_process.main.proc, exit, WARNING, "syslog already started (ignore)");
    res = amxp_subproc_new(&syslog_process.main.proc);
    when_failed_trace(res, exit, ERROR, "Failed to create syslog %d", res);

    when_failed(amxp_slot_connect(amxp_subproc_get_sigmngr(syslog_process.main.proc), "stop", NULL, syslog_process_stopped, NULL), exit);
    syslog_process.main.fd.out = amxp_subproc_open_fd(syslog_process.main.proc, STDOUT_FILENO);
    when_false_trace(syslog_process.main.fd.out > 0, exit, ERROR, "Failed to acquire syslog-ng stdout");
    syslog_process.main.fd.err = amxp_subproc_open_fd(syslog_process.main.proc, STDERR_FILENO);
    when_false_trace(syslog_process.main.fd.err > 0, exit, ERROR, "Failed to acquire syslog-ng stderr");

    subproc_add_fd_reader("syslog-ng stdout", syslog_process.main.fd.out);
    subproc_add_fd_reader("syslog-ng stderr", syslog_process.main.fd.err);

    res = amxp_subproc_vstart(syslog_process.main.proc, syslog_process.main.cmd);
    if(res == 0) {
        when_true(amxp_subproc_wait(syslog_process.main.proc, 300) == 1, exit);
        res = -2;
        SAH_TRACEZ_ERROR(ME, "syslog failed while starting exit=%d cfg=%s", amxp_subproc_get_exitstatus(syslog_process.main.proc), syslog_config.file);
    } else {
        SAH_TRACEZ_ERROR(ME, "failed to start syslog %d", res);
    }

    subproc_read_fd("syslog-ng stderr", syslog_process.main.fd.err);
    subproc_read_fd("syslog-ng stdout", syslog_process.main.fd.out);
exit:
    trace_cmd(&syslog_process.main.cmd, res);
    if(res == 0) {
        syslog_process.status = syslog_status_enabled;
        SAH_TRACEZ_INFO(ME, "syslog started");
    } else if(syslog_process.main.proc != NULL) {
        syslog_process_clean();
    }
    return res;
}

static int syslog_process_control(const char* ctl_cmd) {
    int res = 0;
    int fd_stdout = 0;
    int fd_stderr = 0;
    amxp_subproc_t* ctl = NULL;
    syslog_process_cmd_t cmd = {0};
    memcpy(&cmd, syslog_process.ctl.cmd, sizeof(syslog_process_cmd_t));
    cmd[1] = (char*) ctl_cmd;

    when_null_trace(syslog_process.main.proc, exit, WARNING, "syslog not started (ignore ctl %s)", ctl_cmd);
    when_false_trace(syslog_process_is_running(), exit, ERROR, "syslog not running (ignore ctl %s)", ctl_cmd);

    res = amxp_subproc_new(&ctl);
    when_failed_trace(res, exit, ERROR, "failed to create syslog ctl %s: %d", ctl_cmd, res);

    fd_stdout = amxp_subproc_open_fd(ctl, STDOUT_FILENO);
    when_false_trace(fd_stdout > 0, exit, ERROR, "failed to acquire syslog-ng-ctl stdout");
    fd_stderr = amxp_subproc_open_fd(ctl, STDERR_FILENO);
    when_false_trace(fd_stderr > 0, exit, ERROR, "failed to acquire syslog-ng-ctl stderr");

    res = amxp_subproc_vstart_wait(ctl, syslog_process.ctl.timeout, cmd);
    when_failed_trace(res, exit, ERROR, "syslog ctl %s %s", ctl_cmd, res == 1 ? "timed out" : "failed to start");
    res = amxp_subproc_get_exitstatus(ctl);
    if(res) {
        subproc_read_fd("ctl stderr", fd_stderr);
        subproc_read_fd("ctl stdout", fd_stdout);
    }
    when_failed_trace(res, exit, ERROR, "syslog ctl %s failed with exit code: %d", ctl_cmd, res);
exit:
    trace_cmd(&cmd, res);
    amxp_subproc_delete(&ctl);
    return res;
}

int syslog_process_reload(void) {
    SAH_TRACEZ_INFO(ME, "reloading syslog");
    int res = syslog_process_control("reload");
    if(res == 0) {
        syslog_process.status = syslog_status_enabled;
    } else {
        SAH_TRACEZ_ERROR(ME, "failed to reload syslog");
        syslog_process.status = syslog_status_error;
    }
    return res;
}

int syslog_process_validate_config(const char* config) {
    int res = 0;
    int fd_stdout = 0;
    int fd_stderr = 0;
    amxp_subproc_t* validator = NULL;
    syslog_process_cmd_t cmd = {0};
    memcpy(&cmd, syslog_process.validate.cmd, sizeof(syslog_process_cmd_t));
    cmd[3] = (char*) config;

    res = amxp_subproc_new(&validator);
    when_failed_trace(res, exit, ERROR, "failed to create syslog validate config proc %d", res);

    fd_stdout = amxp_subproc_open_fd(validator, STDOUT_FILENO);
    when_false_trace(fd_stdout > 0, exit, ERROR, "failed to acquire syslog-ng stdout");
    fd_stderr = amxp_subproc_open_fd(validator, STDERR_FILENO);
    when_false_trace(fd_stderr > 0, exit, ERROR, "failed to acquire syslog-ng stderr");

    res = amxp_subproc_vstart_wait(validator, syslog_process.validate.timeout, cmd);
    when_failed_trace(res, exit, ERROR, "validate syslog config %s", res == 1 ? "timed out" : "failed to start");
    res = amxp_subproc_get_exitstatus(validator);
    when_failed_trace(res, exit, ERROR, "validate syslog config failed with exit code: %d", res);
exit:
    trace_cmd(&cmd, res);
    if(res) {
        subproc_read_fd("validate stderr", fd_stderr);
        subproc_read_fd("validate stdout", fd_stdout);
    }
    amxp_subproc_delete(&validator);
    return res;
}

syslog_status_t syslog_process_get_status(void) {
    return syslog_process.status;
}

bool syslog_process_is_running(void) {
    bool ret = false;
    when_null(syslog_process.main.proc, exit);
    ret = amxp_subproc_is_running(syslog_process.main.proc);
exit:
    return ret;
}
