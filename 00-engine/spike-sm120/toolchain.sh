# Sourced by the SM120 launchers after entering the spike directory.
# Prefer explicit paths, then the active Python environment, then CUDA.
if [[ -z ${TRITON_BIN:-} || -z ${TRITON_INC:-} ]]; then
    triton_dir=$(python3 - <<'PY' 2>/dev/null || true
from importlib.util import find_spec
from pathlib import Path
spec = find_spec("triton")
if spec and spec.origin:
    print(Path(spec.origin).parent / "backends" / "nvidia")
PY
)
    if [[ -n $triton_dir && -d $triton_dir/bin ]]; then
        TRITON_BIN=${TRITON_BIN:-$triton_dir/bin}
        TRITON_INC=${TRITON_INC:-$triton_dir/include}
    else
        cuda_root=${CUDA_HOME:-/usr/local/cuda}
        TRITON_BIN=${TRITON_BIN:-$cuda_root/bin}
        TRITON_INC=${TRITON_INC:-$cuda_root/include}
    fi
fi
PTXAS=${PTXAS:-$TRITON_BIN/ptxas-blackwell}
if [[ ! -x $PTXAS && -x $TRITON_BIN/ptxas ]]; then
    PTXAS=$TRITON_BIN/ptxas
fi
if [[ ! -x $PTXAS || ! -s $TRITON_INC/cuda.h ]]; then
    echo "Missing SM120 assembler or cuda.h. Set TRITON_BIN and TRITON_INC or CUDA_HOME." >&2
    return 1
fi
