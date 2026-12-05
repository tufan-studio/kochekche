#!/bin/sh
# Kochekche: build. ./build.sh          the firmware (app/build/kochekche.fwsc), needs Docker on macOS
#                   ./build.sh --host   the host simulator (app/build/host/kochekche_host)
set -e
cd "$(dirname "$0")"
. tools/env.sh
"$KPY" tools/gen_tables.py app/dsp/fm6_tables.h
"$KPY" tools/instruments.py app/gen/instruments.h
"$KPY" tools/makams.py app/gen/makams.h            # the makam tables (tuning.c)
"$KPY" tools/usuls.py app/gen/usuls.h              # the usul table (seq.c)
"$KPY" tools/gen_kfont.py app/gen/kfont.h >/dev/null
"$KPY" tools/gen_ui.py app/gen/kui.h
"$KPY" tools/midi2song.py --maps songs/*.map.json   # the demo songs (none: NO SONG)
exec "$KPY" fm1-base/tools/build.py app "$@"
