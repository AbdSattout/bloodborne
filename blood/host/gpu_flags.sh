# gpu_flags BUILT GLUE OUT: writes the compiler flags for a glue file of ported_gpu/ into OUT: those that the full
# build (host/build.sh in BUILT) used for the original's file it cuts, or the graphics' common ones. The doors into the
# original's online side (net_tests/ref/) get those of its library, the router (ported_net/) the graphics' and miniupnpc.
gpu_flags() {
    local of library=bbgpu common=video_core/amdgpu/tiling.cpp more=
    of=$(sed -nE 's#^// CUT ([^ ]+): .*#\1#p' "$2" | head -1)
    case $2 in
        net_tests/*) library=bbnet; common=shadnet/server_probe.cpp ;;
        */ported_net/*) of=; more="-DMINIUPNP_STATICLIB -I$1/../gpu/bbnet/vendor/shadps4 -I$1/../gpu/bbnet/vendor/shadps4/core/libraries/net -I$(cygpath -m /clang64/include/miniupnpc)" ;;
    esac
    { awk -v of="/${of:-$common}.obj:" -v library="$library" 'index($0, "build gpu/CMakeFiles/" library ".dir/") == 1 && index($0, of){on=1}
        on && /^  (DEFINES|FLAGS|INCLUDES) =/{sub(/^  [A-Z]+ = */,""); print} on && /^$/{exit}' "$1/out/host/build.ninja" |
        sed -E 's/\$:/:/g; s#\\([^"])#/\1#g' | tr '\n' ' '; echo "$more"; } > "$3"
}
