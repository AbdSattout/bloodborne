# gpu_flags BUILT GLUE OUT: writes the compiler flags for a glue file of ported_gpu/ into OUT: those that the full
# build (host/build.sh in BUILT) used for the original's file it cuts, or the graphics' common ones.
gpu_flags() {
    local of; of=$(sed -nE 's#^// CUT ([^ ]+): .*#\1#p' "$2" | head -1)
    awk -v of="/${of:-video_core/amdgpu/tiling.cpp}.obj:" '/^build gpu\/CMakeFiles\/bbgpu.dir\// && index($0, of){on=1}
        on && /^  (DEFINES|FLAGS|INCLUDES) =/{sub(/^  [A-Z]+ = */,""); print} on && /^$/{exit}' "$1/out/host/build.ninja" |
        sed -E 's/\$:/:/g; s#\\([^"])#/\1#g' | tr '\n' ' ' > "$3"
}
