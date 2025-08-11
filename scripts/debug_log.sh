#!/bin/sh
set -e

libdebug=/usr/lib/debuginfo/debug_functions.sh
debug_log_patterns=/usr/lib/debuginfo/debug_log_patterns.txt

if [ ! -f "$libdebug" ]; then
    echo "No debug library found : $libdebug"
    exit 1
fi
. $libdebug

cleanup_defaults() {
    if [ -z "${debug_log_defaults}" ]; then
        return
    fi

    rm -r "${debug_log_defaults}"
}

use_defaults() {
    debug_log_defaults=$(mktemp -d /tmp/debug_log_XXXXXX)
    trap cleanup_defaults EXIT

    debug_log_patterns="${debug_log_defaults}/debug_log_patterns.txt"
    cat << 'EOF' > ${debug_log_patterns}
/tmp 1 syslog_early_boot
/var/log 1 r messages*
/ext/ 1 messages*
EOF
}

if [ ! -f "${debug_log_patterns}" ]; then
    use_defaults
fi

find_log_pattern_files() {
    local log_dir="$1"
    local depth="$2"
    shift 2

    if [ ! -d "${log_dir}" ]; then
        return
    fi

    if [ "$1" == "r" ] || [ "$1" == "regex" ]; then
        shift
        (cd "${log_dir}" && find -type f -maxdepth ${depth} | sed 's:^\./::' | grep -E "$@" | sed "s:^:${log_dir}:")
    else
        find "${log_dir}" -type f -maxdepth ${depth} -name "$@"
    fi
}

find_log_files() {
    local log_pattern
    while read -r log_pattern
    do
        find_log_pattern_files ${log_pattern} | sort -r
    done < "${debug_log_patterns}"
}

dump_dmesg()
{
    show_title "show dmesg"
    show_cmd $SUDO dmesg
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
    for log_file in $(find_log_files)
    do
        print_syslog_file "${log_file}"
    done
}

dump_dmesg
dump_syslog
