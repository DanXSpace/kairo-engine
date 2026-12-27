# Source from a Linux shell to use the optional user-local toolchain.
# Standard system installations need no paths here.
KAIRO_DEPS=${KAIRO_DEPS:-"$HOME/.local/opt/kairo-0.0.25"}
if [ -x "$KAIRO_DEPS/blood/blood" ]; then
    export PATH="$KAIRO_DEPS/blood:$KAIRO_DEPS/local/usr/bin:$PATH"
fi
if [ -x "$KAIRO_DEPS/kairo-clang" ]; then
    export BLOOD_CC="${BLOOD_CC:-$KAIRO_DEPS/kairo-clang}"
    export LD_LIBRARY_PATH="$KAIRO_DEPS/local/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
if [ -f "$KAIRO_DEPS/local/usr/lib/libxdo.so.4" ]; then
    export LD_LIBRARY_PATH="$KAIRO_DEPS/local/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
# Only the test server needs a separate GLVND vendor directory.
vendor="$KAIRO_DEPS/driver/usr/share/glvnd/egl_vendor.d/10_nvidia.json"
if [ -f "$vendor" ] && [ ! -f /usr/share/glvnd/egl_vendor.d/10_nvidia.json ]; then
    export LD_LIBRARY_PATH="$KAIRO_DEPS/driver/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export __EGL_VENDOR_LIBRARY_FILENAMES="${__EGL_VENDOR_LIBRARY_FILENAMES:-$vendor:/usr/share/glvnd/egl_vendor.d/50_mesa.json}"
fi
unset vendor
