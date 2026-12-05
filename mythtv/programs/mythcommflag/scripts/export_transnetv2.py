#!/usr/bin/env python3
"""
Download official TransNetV2 weights and export to ONNX for MythTV AI commflagging.

Usage:
    python3 export_transnetv2.py --output /usr/local/share/mythtv/commflag/models/transnetv2.onnx
"""

import argparse
import hashlib
import os
import shutil
import sys
import tempfile
import subprocess
import urllib.request
from pathlib import Path

EXPECTED_WEIGHTS_SHA256 = (
    "834b10f25ae9e1b4e4f2652fe2843bd2b1388057a435d68b7c52635578fcc04d"
)

MODEL_DEF_URL = (
    "https://raw.githubusercontent.com/soCzech/TransNetV2/master/"
    "inference-pytorch/transnetv2_pytorch.py"
)


WEIGHTS_URLS = [
    "https://huggingface.co/Sn4kehead/TransNetV2/resolve/main/"
    "transnetv2-pytorch-weights.pth",
    "https://huggingface.co/MiaoshouAI/transnetv2-pytorch-weights/"
    "resolve/main/transnetv2-pytorch-weights.pth",
    ]

def download_file(url: str, dest: Path) -> None:
    print(f"Downloading {url} -> {dest}")
    req = urllib.request.Request(url, headers={"User-Agent": "MythTV-AICommFlag/1.0"})
    with urllib.request.urlopen(req, timeout=60) as resp, open(dest, "wb") as out:
        shutil.copyfileobj(resp, out)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def default_output_path() -> Path:
    script_dir = Path(__file__).resolve().parent
    # Installed in <prefix>/bin/export_transnetv2.py -> <prefix>/share/mythtv/...
    if script_dir.name == "bin":
        share_mythtv = script_dir.parent / "share" / "mythtv"
        if share_mythtv.is_dir():
            return share_mythtv / "commflag" / "models" / "transnetv2.onnx"
    # Or invoked from <prefix>/share/mythtv/commflag/export_transnetv2.py
    if script_dir.name == "commflag" and script_dir.parent.name == "mythtv":
        return script_dir / "models" / "transnetv2.onnx"

    for prefix in (Path("/usr/local/share/mythtv"), Path("/usr/share/mythtv")):
        if prefix.is_dir():
            return prefix / "commflag" / "models" / "transnetv2.onnx"

    return Path("/usr/share/mythtv/commflag/models/transnetv2.onnx")

def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate transnetv2.onnx for MythTV AI commercial detection."
    )
    parser.add_argument(
        "-o", "--output",
        type=Path,
        default=default_output_path(),
        help="Output path for transnetv2.onnx (auto-detected from MythTV share dir)",
    )
    parser.add_argument(
        "--weights",
        type=Path,
        default=None,
        help="Optional local path to transnetv2-pytorch-weights.pth",
    )
    parser.add_argument(
        "--opset",
        type=int,
        default=14,
        help="ONNX opset version (default: 14)",
    )
    args = parser.parse_args()

    try:
        import torch
        import torch.nn as nn
    except ImportError as exc:
        print(
            f"Missing required Python package ({exc}).\n"
            "Install CPU-only packages with:\n"
            "  pip install torch --index-url "
            "https://download.pytorch.org/whl/cpu\n"
            "  pip install numpy onnx onnxruntime",
            file=sys.stderr,
        )
        return 1

    args.output.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = Path(tmpdir)
        model_py = tmp / "transnetv2_pytorch.py"
        weights_pth = tmp / "transnetv2-pytorch-weights.pth"

        download_file(MODEL_DEF_URL, model_py)

        if args.weights:
            shutil.copy2(args.weights, weights_pth)
        else:
            last_err = None
            for url in WEIGHTS_URLS:
                try:
                    download_file(url, weights_pth)
                    last_err = None
                    break
                except Exception as exc:
                    print(f"Mirror failed ({exc}); trying next...", file=sys.stderr)
                    last_err = exc
            if last_err is not None:
                print(f"Failed to download weights: {last_err}", file=sys.stderr)
                return 1

        digest = sha256_file(weights_pth)
        if digest != EXPECTED_WEIGHTS_SHA256:
            print(
                f"SHA-256 mismatch for weights file!\n"
                f"  Expected: {EXPECTED_WEIGHTS_SHA256}\n"
                f"  Actual:   {digest}",
                file=sys.stderr,
            )
            return 1
        print(f"Verified weights SHA-256 ({digest[:16]}...)")

        sys.path.insert(0, str(tmp))
        from transnetv2_pytorch import TransNetV2  # type: ignore

        base_model = TransNetV2()
        state_dict = torch.load(weights_pth, map_location="cpu", weights_only=True)
        base_model.load_state_dict(state_dict)
        base_model.eval()

        class TransNetV2Wrapper(nn.Module):
            """Matches Stage1Analyzer.cpp input='input' [1,100,27,48,3] uint8
            and output='single_frame_pred' [1,100,1] logits."""

            def __init__(self, core: nn.Module):
                super().__init__()
                self.core = core

            def forward(self, x: torch.Tensor) -> torch.Tensor:
                single_frame_pred, _ = self.core(x)
                return single_frame_pred

        wrapper = TransNetV2Wrapper(base_model).eval()
        dummy_input = torch.zeros((1, 100, 27, 48, 3), dtype=torch.uint8)

        import warnings

        export_kwargs = dict(
            export_params=True,
            opset_version=args.opset,
            do_constant_folding=True,
            input_names=["input"],
            output_names=["single_frame_pred"],
        )
        if "dynamo" in torch.onnx.export.__code__.co_varnames:
            export_kwargs["dynamo"] = False

        print(f"Exporting ONNX model (opset {args.opset}) to {args.output} ...")
        saved_stderr_fd = os.dup(2)
        try:
            with tempfile.TemporaryFile() as err_buf:
                os.dup2(err_buf.fileno(), 2)
                try:
                    with warnings.catch_warnings():
                        warnings.simplefilter("ignore")
                        torch.onnx.export(
                            wrapper,
                            dummy_input,
                            str(args.output),
                            **export_kwargs,
                        )
                except Exception:
                    os.dup2(saved_stderr_fd, 2)
                    err_buf.seek(0)
                    sys.stderr.buffer.write(err_buf.read())
                    raise
                finally:
                    os.dup2(saved_stderr_fd, 2)
        finally:
            os.close(saved_stderr_fd)

    verify_code = (
        "import sys, numpy as np, onnxruntime as ort\n"
        "sess = ort.InferenceSession(sys.argv[1], providers=['CPUExecutionProvider'])\n"
        "in_m, out_m = sess.get_inputs()[0], sess.get_outputs()[0]\n"
        "out = sess.run(['single_frame_pred'], "
        "{'input': np.zeros((1, 100, 27, 48, 3), dtype=np.uint8)})[0]\n"
        "print(f'Verified ONNX graph: input={in_m.name} {in_m.shape} ({in_m.type}), "
        "output={out_m.name} {out.shape}')\n"
    )
    proc = subprocess.run(
        [sys.executable, "-c", verify_code, str(args.output)],
        capture_output=True,
        text=True,
    )
    if proc.returncode == 0:
        print(proc.stdout.strip())
    elif "No module named 'onnxruntime'" in proc.stderr:
        print(
            "onnxruntime not installed; skipping runtime verification.\n"
            "To enable verification, install it with:\n"
            "  pip install onnxruntime\n"
            "  # or on Fedora: sudo dnf install python3-onnxruntime"
        )
    else:
        print(f"ONNX verification failed:\n{proc.stderr}", file=sys.stderr)
        return 1

    size_mb = os.path.getsize(args.output) / (1024 * 1024)
    print(f"Done! Wrote {args.output} ({size_mb:.1f} MB)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
