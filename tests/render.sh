#!/usr/bin/env bash
# Renders every StickOBD page with sample data to tests/shots/*.png, using the firmware's own drawing code
# (screens.cpp) and the real LovyanGFX library. Needs g++, gcc, git and python3 with Pillow.
set -euo pipefail
cd "$(dirname "$0")"
L=.lgfx; O=.obj; mkdir -p $O shots
[ -d $L/src ] || git -c advice.detachedHead=false clone -q --depth 1 --branch 1.3.2 https://github.com/lovyan03/LovyanGFX $L
F="-w -std=gnu++17 -DLGFX_LINUX_FB -ffunction-sections -fdata-sections -I $L/src"
if [ ! -f $O/done ]; then
  for f in LGFXBase lgfx_fonts lgfx_v1 lgfx_v1_panel lgfx_v1_platforms; do g++ -O1 $F -c $L/src/lgfx/v1/$f.cpp -o $O/$f.o; done
  for f in $L/src/lgfx/utility/*.c; do gcc -w -O1 -c "$f" -o $O/$(basename "$f" .c).o; done
  touch $O/done
fi
g++ -I stubs $F -DHOST_RENDER -O1 -I ../StickOBD host.cpp ../StickOBD/screens.cpp ../StickOBD/pids.cpp ../StickOBD/dtcdb.cpp $O/*.o -Wl,--gc-sections -lpthread -o render
rm -f shots/*.raw && ./render
python3 - <<'P'
import glob
from PIL import Image
for f in sorted(glob.glob('shots/*.raw')):
    Image.frombytes('RGB', (240, 135), open(f, 'rb').read()).save(f[:-4] + '.png')
    print(f[:-4] + '.png')
P
rm -f shots/*.raw
