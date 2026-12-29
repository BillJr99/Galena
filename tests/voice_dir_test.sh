#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
# Discard inherited make overrides so a parent voice build cannot supply the folder.
unset MAKEFLAGS MAKEOVERRIDES MFLAGS VOICE_DIR
check_refusal() {
    expected=$1
    shift
    if out=$(make -n local-voice-install "$@" 2>&1); then
        echo "Unexpected success for $*"
        exit 1
    fi
    case "$out" in
        *"$expected"*) ;;
        *) echo "$out"; exit 1 ;;
    esac
}
check_refusal 'holds no voice source' VOICE_DIR=Makefile/missing
check_refusal 'local-voice-install needs VOICE_DIR'
check_refusal 'local-voice-install needs VOICE_DIR' VOICE_DIR=
VOICE_DIR=Makefile/missing check_refusal 'local-voice-install needs VOICE_DIR'
