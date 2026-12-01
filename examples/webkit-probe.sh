#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>
#
# Run the WebKitGTK phase 0 probe under a virtual display when needed.

set -eu

if [ "$#" -lt 1 ]; then
  echo "usage: $0 <gsword-webkit-probe> [options...]" >&2
  exit 2
fi

probe=$1
shift

run_probe() {
  exec env \
    GDK_BACKEND=x11 \
    GSK_RENDERER=cairo \
    WEBKIT_DISABLE_COMPOSITING_MODE=1 \
    NO_AT_BRIDGE=1 \
    GTK_A11Y=none \
    "$probe" "$@"
}

if [ -n "${DISPLAY:-}" ]; then
  run_probe "$@"
fi

if ! command -v xvfb-run >/dev/null 2>&1; then
  echo "error: DISPLAY is unset and xvfb-run is not installed" >&2
  exit 1
fi

exec xvfb-run -a -s "-screen 0 1440x1000x24" "$0" "$probe" "$@"
