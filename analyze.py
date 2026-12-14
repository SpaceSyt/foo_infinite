"""Optional local MusiCNN analyzer for Infinite. Only file-level embeddings are indexed."""
import argparse
import hashlib
import os
import sqlite3
import struct
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

os.environ["OPENBLAS_NUM_THREADS"] = "1"
os.environ["OMP_NUM_THREADS"] = "1"
import numpy as np
import onnxruntime as ort
import soundfile as sf
import soxr

DIGEST = "a48ad887950a557aefbb4dcddf58ad4802213ff5fc6fb51eda3507cd797bb9b0"
EXTENSIONS = {".wav", ".flac", ".ogg", ".mp3", ".opus", ".aif", ".aiff"}
WINDOW = np.hanning(513)[:-1].astype("f")
# Slaney mel scale, 96 area-normalized bands, 0..8 kHz.
scale = np.log(6.4)/27
mel = np.linspace(0, 15 + np.log(8)/scale, 98)
hz = np.where(mel <= 15, mel*1000/15, 1000*np.exp(scale*(mel-15)))
freq = np.arange(257)[:, None]*31.25
left = (freq-hz[:-2])/(hz[1:-1]-hz[:-2])
right = (hz[2:]-freq)/(hz[2:]-hz[1:-1])
FILTERS = (np.minimum(left,right).clip(0)*2/(hz[2:]-hz[:-2])).astype("f")


def patches(sound):
    rate = sound.samplerate
    length = min(9*rate, sound.frames)
    if length <= 0:
        raise ValueError("empty audio")
    pieces = []
    for offset in dict.fromkeys(max(0, min(sound.frames-length, int(sound.frames*p)-length//2))
                                for p in (0.2, 0.5, 0.8)):
        sound.seek(offset)
        x = sound.read(length, dtype="float32", always_2d=True)
        mono = x.mean(axis=1)
        if np.max(np.abs(mono)) < 1e-5:
            mono = x[:, np.argmax(np.max(np.abs(x), axis=0))]
        if np.max(np.abs(mono)) < 1e-5:
            continue
        y = soxr.resample(mono, rate, 16000, quality="HQ")
        y = np.pad(y,(256, 256+max(0,186*256-len(y))))
        frames = np.lib.stride_tricks.sliding_window_view(y,512)[::256]
        n = len(frames)//187*187
        power = np.abs(np.fft.rfft(frames[:n]*WINDOW))**2
        pieces.append(np.log10(1+10000*(power@FILTERS)).reshape(-1,187,96))
    if not pieces:
        raise ValueError("silent excerpts")
    return np.concatenate(pieces).astype("f",copy=False)


def analyze(path, model):
    with sf.SoundFile(path) as audio:
        batch = patches(audio)
    vectors, = model.run(None, {model.get_inputs()[0].name: batch})
    v = vectors.mean(axis=0)
    norm = np.linalg.norm(v)
    if v.shape != (200,) or not np.isfinite(norm) or norm < 1e-8:
        raise ValueError("invalid embedding")
    return (v/norm).astype("<f4").tobytes()


def export(dest, entries):
    tmp = dest.with_suffix(".tmp")
    with tmp.open("wb") as stream:
        stream.write(struct.pack("<8sI",b"INFMUS01",len(entries)))
        for name,(size, stamp, vec) in entries.items():
            key = name.encode("utf8")
            stream.write(struct.pack("<IQQ",len(key),size,stamp))
            stream.write(key)
            stream.write(vec)
    os.replace(tmp,dest)


def run(args):
    start = time.monotonic()
    folder = args.output
    folder.mkdir(parents=True, exist_ok=True)
    files = set()
    for root in args.roots:
        if not root.is_dir():
            raise FileNotFoundError(root)
        files.update(p.absolute() for p in root.rglob("*") if p.suffix.lower() in EXTENSIONS and p.is_file())
    if args.manifest:
        files.update(Path(p) for p in args.manifest.read_text(encoding="utf-8-sig").splitlines()
                     if p and Path(p).suffix.lower() in EXTENSIONS)
    if not files:
        raise ValueError("no supported local audio")
    db = sqlite3.connect(folder/"cache-v1.sqlite")
    db.execute("create table if not exists tracks (path text primary key,size integer,stamp integer,vector blob)")
    cached = {name:(size,stamp,vec) for name,size,stamp,vec in db.execute("select * from tracks")}
    ready, todo, errors = {}, [], []
    for p in sorted(files):
        try:
            st = p.stat()
            stamp = st.st_mtime_ns//100 + 116444736000000000
            entry = cached.get(str(p))
            if entry and entry[:2] == (st.st_size,stamp) and len(entry[2])==800:
                ready[str(p)] = entry
            else:
                todo.append((p,st.st_size,stamp))
        except OSError as e:
            errors.append(f"{p}\t{e}")
    hits = len(ready)
    print(f"files={len(files)} cached={hits} pending={len(todo)}",flush=True)
    if todo:
        raw = args.model.read_bytes()
        if hashlib.sha256(raw).hexdigest() != DIGEST:
            raise ValueError("MusiCNN model hash mismatch")
        options = ort.SessionOptions()
        options.intra_op_num_threads = options.inter_op_num_threads = 1
        model = ort.InferenceSession(raw,options,providers=["CPUExecutionProvider"])

        def worker(item):
            try:
                return analyze(item[0],model)
            except Exception as exc:
                return str(exc)

        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for n,((path,size,stamp),v) in enumerate(zip(todo,pool.map(worker,todo)),1):
                if isinstance(v,bytes):
                    ready[str(path)] = (size,stamp,v)
                    db.execute("insert or replace into tracks values(?,?,?,?)",(str(path),size,stamp,v))
                else:
                    errors.append(f"{path}\t{v}")
                if n%50==0 or n==len(todo):
                    db.commit()
                    print(f"{n}/{len(todo)} errors={len(errors)} elapsed={time.monotonic()-start:.1f}s",flush=True)
    db.close()
    (folder/"analysis-errors.txt").write_text("\n".join(errors), encoding="utf8")
    if not ready:
        raise ValueError("No usable embeddings. Previous index retained.")
    export(folder/"audio-v1.bin",ready)
    print(f"indexed={len(ready)} cached={hits} failed={len(errors)}", flush=True)
    return 2 if errors else 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("roots", type=Path, nargs="*")
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--model", type=Path, default=Path(__file__).with_name("musicnn_embedding.onnx"))
    parser.add_argument("--jobs", type=int, default=min(6,max(1,(os.cpu_count() or 2)//3)))
    sys.exit(run(parser.parse_args()))
