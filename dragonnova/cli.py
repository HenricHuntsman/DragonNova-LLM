#!/usr/bin/env python3
# dragonnova — official command-line interface for the DragonNova-LLM engine.
#
# DragonNova-LLM is a pure x86-64 assembly (zero-libc, statically linked) Qwen3
# inference engine. This CLI is a thin, dependency-free (stdlib only) front-end
# that locates the engine + model, applies configuration, and runs it.
#
# Works both from a source checkout (./bin/dragonnova ...) and when installed
# (make install -> /usr/local/bin/dragonnova).
#
# Exit codes: 0 ok, 1 usage/config error, 2 engine/model missing, 3 run failure.

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

PROG = "dragonnova"
VERSION = "2.1.0"


# ---------------------------------------------------------------------------
# Path resolution
# ---------------------------------------------------------------------------

def _first_existing(paths):
    for p in paths:
        if p and Path(p).exists():
            return Path(p)
    return None


def repo_root():
    """Source-checkout root (parent of the dir holding this script)."""
    here = Path(__file__).resolve().parent
    return here.parent if here.name in ("bin", "dragonnova") else here


def find_engine():
    here = Path(__file__).resolve().parent
    candidates = []
    env = os.environ.get("DRAGONNOVA_ENGINE")
    if env:
        candidates.append(env)
    candidates += [
        here / "asm-llm",                       # installed: lib/dragonnova/asm-llm
        repo_root() / "build" / "asm-llm",      # source checkout
        Path("/usr/local/lib/dragonnova/asm-llm"),
        Path("/usr/lib/dragonnova/asm-llm"),
    ]
    return _first_existing(candidates)


def data_dirs():
    dirs = []
    env = os.environ.get("DRAGONNOVA_DATA")
    if env:
        dirs.append(Path(env))
    dirs += [
        Path.home() / ".local" / "share" / "dragonnova",
        Path("/usr/local/share/dragonnova"),
        Path("/usr/share/dragonnova"),
        repo_root(),
    ]
    return dirs


def find_model(explicit=None):
    if explicit:
        p = Path(explicit)
        return p if p.exists() else None
    env = os.environ.get("DRAGONNOVA_MODEL")
    if env:
        p = Path(env)
        return p if p.exists() else None
    for d in data_dirs():
        for cand in (d / "models" / "qwen3-0.6b-q8_0.asmbin",
                     d / "qwen3-0.6b-q8_0.asmbin"):
            if cand.exists():
                return cand
    return None


# ---------------------------------------------------------------------------
# Configuration: ~/.config/dragonnova/config  (KEY=VALUE, # comments)
# ---------------------------------------------------------------------------

def load_config():
    cfg = {
        "threads": os.environ.get("DRAGONNOVA_THREADS", "4"),
        "ctx": os.environ.get("DRAGONNOVA_CTX", "2048"),
        "temp": os.environ.get("DRAGONNOVA_TEMP", "0.0"),
        "topp": os.environ.get("DRAGONNOVA_TOPP", "0.95"),
        "seed": os.environ.get("DRAGONNOVA_SEED", "42"),
    }
    path = Path.home() / ".config" / "dragonnova" / "config"
    if path.exists():
        for line in path.read_text().splitlines():
            line = line.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            k, v = k.strip(), v.strip()
            if k in cfg and not os.environ.get("DRAGONNOVA_" + k.upper()):
                cfg[k] = v
    return cfg


# ---------------------------------------------------------------------------
# Engine invocation
# ---------------------------------------------------------------------------

def run_engine(engine, model, args, passthrough):
    cmd = [str(engine), "-m", str(model)]
    cfg = load_config()
    cmd += ["-t", str(args.threads or cfg["threads"])]
    ctx = args.ctx or cfg["ctx"]
    if ctx:
        cmd += ["-c", str(ctx)]
    if args.raw:
        cmd.append("--raw")
    if args.chat:
        cmd.append("--chat")
    if args.think:
        cmd.append("--think")
    if args.temperature is not None:
        cmd += ["--temp", str(args.temperature)]
    elif float(cfg["temp"]) != 0.0:
        cmd += ["--temp", str(cfg["temp"])]
    if args.topp is not None:
        cmd += ["--topp", str(args.topp)]
    if args.seed is not None:
        cmd += ["--seed", str(args.seed)]
    if args.tokens:
        cmd += ["--tokens", args.tokens]
    if args.pretok:
        cmd.append("--pretok")
    if args.no_batch:
        cmd.append("--no-batch")
    if args.n is not None:
        cmd += ["-n", str(args.n)]
    if args.prompt is not None:
        cmd += ["-p", args.prompt]
    cmd += passthrough
    return cmd


def exec_engine(cmd):
    try:
        return subprocess.call(cmd)
    except FileNotFoundError:
        print(f"{PROG}: engine vanished before exec: {cmd[0]}", file=sys.stderr)
        return 3
    except KeyboardInterrupt:
        return 130


# ---------------------------------------------------------------------------
# Subcommands
# ---------------------------------------------------------------------------

def cmd_run(args, passthrough):
    engine = find_engine()
    if not engine:
        print(f"{PROG}: engine not found (build it or set DRAGONNOVA_ENGINE)", file=sys.stderr)
        return 2
    model = find_model(args.model)
    if not model:
        print(f"{PROG}: model not found (set DRAGONNOVA_MODEL or run: make dragonnova-fetch)", file=sys.stderr)
        return 2
    return exec_engine(run_engine(engine, model, args, passthrough))


def cmd_chat(args, passthrough):
    args.chat = True
    return cmd_run(args, passthrough)


def cmd_bench(args, passthrough):
    engine = find_engine()
    if not engine:
        print(f"{PROG}: engine not found", file=sys.stderr)
        return 2
    model = find_model(args.model)
    if not model:
        print(f"{PROG}: model not found", file=sys.stderr)
        return 2
    print(f"{PROG}: benchmarking {model.name} (128 tokens each)")
    results = []
    for t in [1, 2, 4, 6, 8, 12]:
        cmd = [str(engine), "-m", str(model), "-p",
               "The history of computing began with", "-n", "128", "--raw", "-t", str(t)]
        p = subprocess.run(cmd, capture_output=True, text=True)
        out = p.stderr + p.stdout
        # engine prints a "decode :" line: "decode : N tok in T ms (R tok/s, threads=T)"
        m = re.search(r"decode\s*:[^\n]*\(([0-9.]+) tok/s", out)
        if m:
            results.append((t, float(m.group(1))))
            print(f"  threads={t:<2} {m.group(1)} tok/s")
    if results:
        best = max(results, key=lambda r: r[1])
        print(f"{PROG}: best {best[1]:.2f} tok/s @ {best[0]} threads")
    return 0


def _cpu_features():
    """Return the set of x86 CPU feature flags from /proc/cpuinfo (empty if unknown)."""
    try:
        with open("/proc/cpuinfo") as f:
            for line in f:
                if line.startswith("flags"):
                    return set(line.split(":", 1)[1].split())
    except OSError:
        pass
    return set()


def cmd_doctor(args, passthrough):
    print(f"== {PROG} {VERSION} doctor ==")
    engine = find_engine()
    print(f"  engine : {engine or 'MISSING'}")
    model = find_model(args.model)
    print(f"  model  : {model or 'MISSING'}")
    cfg = load_config()
    print(f"  config : threads={cfg['threads']} ctx={cfg['ctx']} temp={cfg['temp']}")
    feats = _cpu_features()
    if feats:
        has = lambda f: "yes" if f in feats else "no"
        vnni = "avx512vnni" in feats or "avx_vnni" in feats
        print(f"  cpu    : avx2={has('avx2')} fma={has('fma')} "
              f"avx512={has('avx512f')} vnni={'yes' if vnni else 'no'}")
        if vnni and "avx512f" in feats:
            print("           -> batched prefill will use the AVX-512 VNNI kernel")
        else:
            print("           -> batched prefill uses the AVX2/FMA fallback")
    for tool in ["nasm", "ld", "objcopy"]:
        p = shutil.which(tool)
        print(f"  {'ok  ' if p else 'MISS'} {tool}" + (f" -> {p}" if p else ""))
    if shutil.which("nvidia-smi"):
        try:
            g = subprocess.run(["nvidia-smi", "--query-gpu=name,compute_cap",
                                "--format=csv,noheader"], capture_output=True, text=True).stdout.strip()
            print(f"  gpu    : {g}")
        except Exception:
            pass
    return 0 if (engine and model) else 2


def cmd_models(args, passthrough):
    found = False
    for d in data_dirs():
        mdir = d / "models"
        if mdir.is_dir():
            for f in sorted(mdir.glob("*.asmbin")):
                print(f"{f}  ({f.stat().st_size/1e6:.1f} MB)")
                found = True
    if not found:
        print("(no models found)")
    return 0


def cmd_version(args, passthrough):
    print(f"{PROG} {VERSION}")
    return 0


# ---------------------------------------------------------------------------
# Argument parsing
# ---------------------------------------------------------------------------

def build_parser():
    p = argparse.ArgumentParser(
        prog=PROG,
        description="DragonNova-LLM — pure x86-64 assembly Qwen3 inference engine (CPU).")
    p.add_argument("--version", action="version", version=f"{PROG} {VERSION}")
    sub = p.add_subparsers(dest="command")

    def common(sp):
        sp.add_argument("-m", "--model", help="path to .asmbin model")
        sp.add_argument("-t", "--threads", type=int, help="CPU threads")
        sp.add_argument("-c", "--ctx", type=int, help="context length")
        sp.add_argument("--raw", action="store_true", help="no Qwen3 chat template")
        sp.add_argument("--think", action="store_true", help="Qwen3 <think> mode")
        sp.add_argument("--temp", "--temperature", dest="temperature", type=float)
        sp.add_argument("--topp", dest="topp", type=float)
        sp.add_argument("--seed", type=int)
        sp.add_argument("--tokens", help="exact comma-separated token IDs")
        sp.add_argument("--pretok", action="store_true")
        sp.add_argument("--no-batch", dest="no_batch", action="store_true")
        sp.set_defaults(chat=False)

    sp = sub.add_parser("run", help="generate from a prompt")
    common(sp)
    sp.add_argument("-p", "--prompt")
    sp.add_argument("-n", type=int, help="max tokens")
    sp.set_defaults(func=cmd_run)

    sp = sub.add_parser("chat", help="interactive multi-turn chat")
    common(sp)
    sp.add_argument("-p", "--prompt")
    sp.add_argument("-n", type=int)
    sp.set_defaults(func=cmd_chat)

    sp = sub.add_parser("bench", help="benchmark decode speed across thread counts")
    common(sp)
    sp.add_argument("-n", type=int)
    sp.set_defaults(func=cmd_bench)

    sp = sub.add_parser("doctor", help="check engine, model and toolchain")
    common(sp)
    sp.set_defaults(func=cmd_doctor)

    sp = sub.add_parser("models", help="list installed models")
    sp.set_defaults(func=cmd_models)

    sp = sub.add_parser("version", help="print version")
    sp.set_defaults(func=cmd_version)

    return p


def main(argv):
    parser = build_parser()
    # Split passthrough args (after `--`) so unknown engine flags still work.
    if "--" in argv:
        i = argv.index("--")
        argv, passthrough = argv[:i], argv[i + 1:]
    else:
        passthrough = []
    args = parser.parse_args(argv)
    if not getattr(args, "command", None):
        parser.print_help()
        return 1
    return args.func(args, passthrough)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))