#!/bin/sh
set -e

LIBDEBUG=/usr/lib/debuginfo/debug_functions.sh

if [ ! -f "$LIBDEBUG" ]; then
    echo "No debug library found : $LIBDEBUG"
    exit 1
fi

. $LIBDEBUG

find_log_files() {
    if [ -d "/var/log" ]; then
        find "/var/log" -type f
    fi
    if [ -d "/data/log" ]; then
        find "/data/log" -type f
    fi
    if [ -d "/ext" ]; then
        find "/ext" -type f -maxdepth 1 -name "messages*"
    fi
}

dump_dmesg()
{
    show_title "show dmesg"
    show_cmd dmesg
}

print_syslog_file()
{
    show_title " ##|$1|##"
    # assumption: if we have gz log-files on the system, we assume zcat is also there
    case "$1" in
    *.gz )
        zcat $1 2>/dev/null
        ;;
    *)
        cat $1  2>/dev/null
        ;;
    esac
}

dump_syslog()
{
    show_title "Show all syslog messages"
    for log_file in $(find_log_files | sort -r)
    do
        print_syslog_file "${log_file}"
    done
}

dump_dmesg
dump_syslog
