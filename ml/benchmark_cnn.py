"""PC CPU batch-one latency; not an STM32 timing estimate."""
import hashlib
import json
from pathlib import Path
import platform
import time

import numpy as np
import torch
from threadpoolctl import threadpool_limits

from .cnn_data import normalized
from .evaluate_cnn import replay
from .pipeline import log_mel
from .step1 import write_json


def measure(operation, warmup, iterations):
    for _ in range(warmup):
        operation()
    timings = []
    for _ in range(iterations):
        started = time.perf_counter_ns()
        operation()
        timings.append((time.perf_counter_ns() - started) / 1e6)
    return dict(median_ms=float(np.median(timings)), p95_ms=float(np.percentile(timings, 95)))


def main():
    directory = Path("data/ml/step2a")
    config = json.loads((directory / "configuration.json").read_text())["training"]
    with threadpool_limits(limits=config["blas_threads"]), torch.inference_mode():
        # Set after threadpoolctl: its OpenMP limit can otherwise override PyTorch.
        torch.set_num_threads(config["torch_threads"])
        measured_threads = torch.get_num_threads()
        model = replay(directory)
        norm = np.load(directory / "normalization.npz")
        # Fixed synthetic PCM fixture: benchmarks access no evaluation audio.
        pcm = np.rint(6000*np.sin(2*np.pi*440*np.arange(16000)/16000)).astype(np.int16)
        def preprocess():
            samples = pcm.astype(np.float64) / 32768
            samples -= samples.mean()
            return torch.from_numpy(normalized(log_mel(samples), norm["mean"], norm["std"])[None, None])
        inputs = preprocess()
        model_only = measure(lambda: model(inputs), config["benchmark_warmup"], config["benchmark_iterations"])
        total = measure(lambda: model(preprocess()), config["benchmark_warmup"], config["benchmark_iterations"])
    report = dict(model_only=model_only, preprocessing_and_model=total, batch=1,
                  warmup=config["benchmark_warmup"], iterations=config["benchmark_iterations"],
                  torch_threads=measured_threads, blas_threads=config["blas_threads"],
                  processor=platform.processor(), platform=platform.system(),
                  parameter_count=sum(p.numel() for p in model.parameters()),
                  checkpoint_bytes=(directory / "selected.pt").stat().st_size,
                  parameter_bytes=sum(p.numel()*p.element_size() for p in model.parameters()),
                  input="synthetic 440 Hz PCM16, amplitude 6000; no resampling required",
                  hop_ms=500, p95_below_hop=total["p95_ms"] < 500)
    write_json(directory / "benchmark.json", report)
    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
              for p in sorted(directory.iterdir()) if p.is_file() and p.name != "sha256.json"}
    write_json(directory / "sha256.json", hashes)
    print(json.dumps(report, indent=2), flush=True)
    print(f"SHA-256 manifest: {len(hashes)} artifacts", flush=True)


if __name__ == "__main__":
    main()
