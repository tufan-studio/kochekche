# Source this before building: . tools/env.sh
# Apple's compiler for the host simulator (an Anaconda shell sets CC to its own, which has no macOS SDK),
# Homebrew's FriBiDi for Pillow's text layout (font rasterising), the project venv's Python.
export CC=/usr/bin/cc
unset CFLAGS DEBUG_CFLAGS CPPFLAGS LDFLAGS
export DYLD_LIBRARY_PATH=/opt/homebrew/lib
export JIELI_TOOLCHAIN="$HOME/.jieli/toolchain"
export AC79_SDK="$HOME/.jieli/ac79-sdk"
export PATH="/Applications/Docker.app/Contents/Resources/bin:$PATH"
KPY="$(cd "$(dirname "${BASH_SOURCE:-$0}")/.." 2>/dev/null && pwd)/.venv/bin/python"
export KPY
