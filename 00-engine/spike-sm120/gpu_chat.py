#!/usr/bin/env python3
# gpu_chat.py — text-in / text-out on the GPU (SM120).
# Pipeline: tokenize (asm-llm --pretok) -> GPU autoregressive generate
# (gpu_generate_host) -> detokenize (tok_raw from the .asmbin blob).
# The GPU path is bit-exact with the CPU engine (see run-all.sh).
import os, re, sys, struct, subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
ENGINE = os.environ.get("DRAGONNOVA_ENGINE", os.path.join(ROOT, "build", "asm-llm"))
MODEL = os.environ.get("DRAGONNOVA_MODEL", os.path.join(ROOT, "models", "qwen3-0.6b-q8_0.asmbin"))
GENBIN = os.path.join(HERE, "gpu_generate_host")
CUBINS = [os.path.join(HERE, k + ".cubin") for k in ("layers", "f32mat", "mlp", "gqa", "vadd")]
VOCAB = 151936

class Detok:
    def __init__(self, path):
        self.f = open(path, "rb"); self.f.seek(128); self.blob = self.f.read()
        off_off = 64 + 256 * 4
        self.f.seek(128 + off_off)
        self.offs = struct.unpack("<%dI" % (VOCAB + 1), self.f.read((VOCAB + 1) * 4))
        rs = off_off + (VOCAB + 1) * 4; rs = ((rs + 63) // 64) * 64
        self.raw_start = rs
    def decode(self, ids):
        out = b""
        for i in ids:
            a, b = self.offs[i], self.offs[i + 1]
            self.f.seek(128 + self.raw_start + a); out += self.f.read(b - a)
        return out.decode("utf-8", "replace")

def tokenize(prompt):
    r = subprocess.run([ENGINE, "-m", MODEL, "--pretok", "-p", prompt, "-n", "0",
                        "--raw", "--print-tokens"], capture_output=True, text=True)
    m = re.search(r"PROMPT_TOKENS:([0-9,]+)", r.stderr)
    if not m:
        raise RuntimeError("tokenize failed: " + r.stderr[:200])
    return [int(x) for x in m.group(1).split(",") if x != ""]

def generate(tokens, n):
    r = subprocess.run([GENBIN, MODEL] + CUBINS + [str(n)] + [str(t) for t in tokens],
                       capture_output=True, text=True)
    m = re.search(r"GENERATED IDS:([0-9 ]+)", r.stdout)
    if not m:
        raise RuntimeError("generate failed: " + r.stdout[-300:] + r.stderr[-300:])
    return [int(x) for x in m.group(1).split()]

def main():
    det = Detok(MODEL)
    n = int(os.environ.get("GEN", "24"))
    if len(sys.argv) > 1:
        prompt = " ".join(sys.argv[1:]); interactive = False
    else:
        prompt = None; interactive = True
    print(f"DragonNova GPU chat · {os.path.basename(MODEL)} · gen={n} · GPU SM120")
    while True:
        if interactive:
            try: prompt = input("you> ").strip()
            except (EOFError, KeyboardInterrupt): print("bye."); return
            if not prompt: continue
            if prompt in ("/quit", "/exit"): print("bye."); return
        toks = tokenize(prompt)
        gen = generate(toks, n)
        text = det.decode(gen)
        print("gpu> " + text)
        if not interactive: return

if __name__ == "__main__":
    main()