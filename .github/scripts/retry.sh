#!/usr/bin/env bash
# Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
# SPDX-License-Identifier: Apache-2.0

# Retry transient package-manager failures; do not use for builds or tests.
set -u
for attempt in 1 2 3; do
    "$@" && exit 0
    status=$?
    if [ "$attempt" -eq 3 ]; then
        exit "$status"
    fi
    sleep "$((attempt * 5))"
done
