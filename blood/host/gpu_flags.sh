# gpu_flags BUILT GLUE OUT: writes the compiler flags for a glue file of ported_gpu/ into OUT: those that the full
# build (host/build.sh in BUILT) used for the original's file it cuts, or the graphics' common ones. For the online
# side (ported_net/, net_tests/ref/) likewise those of its library.
gpu_flags() {
    local of library=bbgpu common=video_core/amdgpu/tiling.cpp
    case $2 in *_net/*|net_tests/*) library=bbnet; common=shadnet/server_probe.cpp ;; esac
    of=$(sed -nE 's#^// CUT ([^ ]+): .*#\1#p' "$2" | head -1)
    awk -v of="/${of:-$common}.obj:" -v library="$library" 'index($0, "build gpu/CMakeFiles/" library ".dir/") == 1 && index($0, of){on=1}
        on && /^  (DEFINES|FLAGS|INCLUDES) =/{sub(/^  [A-Z]+ = */,""); print} on && /^$/{exit}' "$1/out/host/build.ninja" |
        sed -E 's/\$:/:/g; s#\\([^"])#/\1#g' | tr '\n' ' ' > "$3"
}
