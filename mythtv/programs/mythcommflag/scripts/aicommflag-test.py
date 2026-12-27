#!/usr/bin/env python3
"""
aicommflag-test.py - Regression test harness for MythTV AI Commercial Detection.

Scans subdirectories of --work for *.real ground-truth files, runs
mythcommflag (--method ai) in either full Stage 1+2 mode or Stage 2 replay mode,
and compares the newly generated report against the previous report to highlight
Stage 1 and Stage 2 improvements and regressions separately.

The subdirectory name (e.g. Megastorm-HuricanHarey) is used as the recording
name in reports, while the .real filename (e.g. 40091_20260905051000.real)
determines the video file to search for recursively under --video.

# Replay all recordings that already have .tsv files (Stage 1 runs automatically if .tsv is missing)
./aicommflag-test.py --video /mythtv --work ~/TSV

# Force full Stage 1 + Stage 2 on a single recording
./aicommflag-test.py --video /mythtv --work ~/TSV \
    --stage1 --only Megastorm-HuricanHarey

# Re-run the regression comparison against a specific earlier version without invoking mythcommflag
./aicommflag-test.py --work ~/TSV --compare-only --baseline v37-Pre-913
"""

from __future__ import annotations

import argparse
import dataclasses
import datetime as dt
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Dict, List, Optional, Tuple


VIDEO_EXTS = (".ts", ".mkv", ".mp4", ".mpg")


# ---------------------------------------------------------------------------
# Data models
# ---------------------------------------------------------------------------

@dataclasses.dataclass
class GTBreak:
    start: float              # seconds (or frames before conversion)
    end: float                # seconds (or frames before conversion)
    promo_start: Optional[float] = None
    kind: str = "mid"         # "preroll", "mid", "postroll"
    optional: bool = False    # e.g. pre-roll ("no problem if missed")


@dataclasses.dataclass
class GroundTruth:
    path: Path
    is_frames: bool
    breaks: List[GTBreak]
    warnings: List[str]


@dataclasses.dataclass
class DetBreak:
    start_sec: float
    end_sec: float
    start_frame: int
    end_frame: int


@dataclasses.dataclass
class ReportData:
    path: Path
    version: str
    branch: str
    video_file: str
    fps: Optional[float]
    total_frames: int
    elapsed_sec: Optional[float]
    bug_learned: str
    stage1_breaks: Optional[List[DetBreak]]
    breaks: List[DetBreak]    # Final (Stage 2 if enabled, else Stage 1)


@dataclasses.dataclass
class BreakMatch:
    gt: GTBreak
    det: Optional[DetBreak]
    start_err: float = 0.0    # >= 0, respects [promo_start, comm_start] window
    raw_start_delta: float = 0.0
    end_delta: float = 0.0    # det_end - gt_end (+ means overshoot into show)
    is_overshoot: bool = False


@dataclasses.dataclass
class EvalResult:
    stage: str
    matches: List[BreakMatch]
    false_positives: List[DetBreak]
    missed_count: int
    overshoot_count: int
    overshoot_secs: float
    mean_start_err: float
    mean_end_err: float
    max_overshoot: float
    score: float              # lower is better


# ---------------------------------------------------------------------------
# Helpers: time / version / subprocess
# ---------------------------------------------------------------------------

def fmt_clock(sec: float) -> str:
    neg = sec < 0
    sec = abs(sec)
    total_ms = int(round(sec * 1000.0))
    ms = total_ms % 1000
    s = (total_ms // 1000) % 60
    m = (total_ms // 60000) % 60
    h = total_ms // 3600000
    prefix = "-" if neg else ""
    if h > 0:
        return f"{prefix}{h}:{m:02d}:{s:02d}.{ms:03d}"
    return f"{prefix}{m:02d}:{s:02d}.{ms:03d}"


def parse_timestamp(token: str) -> Optional[float]:
    """
    Parse timestamps like:
      18:28.232
      1:00:40.314
      32.07.771     (common typo: dot instead of colon)
      1:24.55.692   (common typo: dot instead of colon)
    """
    tok = token.strip()
    # Standard H:MM:SS(.mmm)
    m = re.fullmatch(r"(\d+):(\d{1,2}):(\d{1,2})(?:\.(\d+))?", tok)
    if m:
        h, mins, secs, frac = m.groups()
        return int(h) * 3600 + int(mins) * 60 + int(secs) + (
            float("0." + frac) if frac else 0.0
        )
    # Typo H:MM.SS.mmm (requires two dots so H:MM.mmm is not misparsed)
    m = re.fullmatch(r"(\d+):(\d{1,2})\.(\d{1,2})\.(\d+)", tok)
    if m:
        h, mins, secs, frac = m.groups()
        return int(h) * 3600 + int(mins) * 60 + int(secs) + float("0." + frac)
    # Standard MM:SS(.mmm)
    m = re.fullmatch(r"(\d{1,2}):(\d{1,2})(?:\.(\d+))?", tok)
    if m:
        mins, secs, frac = m.groups()
        return int(mins) * 60 + int(secs) + (
            float("0." + frac) if frac else 0.0
        )
    # Typo MM.SS.mmm (requires two dots)
    m = re.fullmatch(r"(\d{1,2})\.(\d{1,2})\.(\d+)", tok)
    if m:
        mins, secs, frac = m.groups()
        return int(mins) * 60 + int(secs) + float("0." + frac)
    return None


def get_mythtv_version(mythcommflag_bin: str) -> Tuple[str, str]:
    """Query `mythcommflag --version` for MythTV Version and Branch."""
    try:
        proc = subprocess.run(
            [mythcommflag_bin, "--version"],
            capture_output=True,
            text=True,
            timeout=10,
        )
        output = proc.stdout + "\n" + proc.stderr
    except Exception:
        return ("unknown", "unknown")

    ver = "unknown"
    branch = "unknown"
    for line in output.splitlines():
        if line.startswith("MythTV Version"):
            ver = line.split(":", 1)[1].strip()
        elif line.startswith("MythTV Branch"):
            branch = line.split(":", 1)[1].strip()
    return (ver, branch)


def sanitize_version_for_filename(version: str) -> str:
    """Make a MythTV version string safe for use inside a filename."""
    cleaned = re.sub(r"[^A-Za-z0-9._+-]+", "_", version.strip())
    return cleaned or "unknown"


def video_stem_from_real(real_path: Path) -> str:
    """
    Extract the video stem from a .real filename:
      40091_20260905051000.real    -> 40091_20260905051000
      40091_20260905051000.ts.real -> 40091_20260905051000
    """
    stem = real_path.stem
    for ext in VIDEO_EXTS:
        if stem.lower().endswith(ext):
            return stem[: -len(ext)]
    return stem


def infer_fps_from_tsv(tsv_path: Path) -> Optional[float]:
    """Read the last valid telemetry sample from a .tsv to estimate fps."""
    if not tsv_path.is_file():
        return None
    try:
        last_line = None
        with tsv_path.open("r", encoding="utf-8", errors="replace") as f:
            for line in f:
                parts = line.split("\t")
                if len(parts) >= 2 and parts[0].isdigit():
                    last_line = parts
        if last_line:
            frame = int(last_line[0])
            sec = float(last_line[1])
            if sec > 10.0 and frame > 100:
                return frame / sec
    except Exception:
        pass
    return None


# ---------------------------------------------------------------------------
# Parsers: .real ground-truth and AICOMMFLAG_REPORT
# ---------------------------------------------------------------------------

def parse_real_file(real_path: Path, fps: float, total_secs: float) -> GroundTruth:
    """
    Parse a .real file in either frame-number format:
        45601 - comm starts
        60912 - comm ends
    or timestamp format:
        18:28.232 comm starts
        23:29.304 comm ends
    """
    lines = real_path.read_text(encoding="utf-8", errors="replace").splitlines()
    warnings: List[str] = []

    raw_events: List[Tuple[float, str, bool, int]] = []  # (val, desc, is_frame, lineno)
    frame_hits = 0
    time_hits = 0

    for lineno, raw in enumerate(lines, start=1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue

        # Try timestamp at start of line
        m_ts = re.match(r"^(\d+(?:[:.]\d{1,2}){1,2}(?:\.\d+)?)\s*[-–]?\s*(.+)$", line)
        if m_ts:
            ts_val = parse_timestamp(m_ts.group(1))
            if ts_val is not None:
                time_hits += 1
                raw_events.append((ts_val, m_ts.group(2).strip(), False, lineno))
                continue

        # Try integer frame number at start of line
        m_fr = re.match(r"^(\d+)\s*[-–:]\s*(.+)$", line)
        if m_fr:
            frame_hits += 1
            raw_events.append((float(int(m_fr.group(1))), m_fr.group(2).strip(), True, lineno))
            continue

    is_frames = frame_hits >= time_hits and frame_hits > 0
    breaks: List[GTBreak] = []
    pending_promo: Optional[float] = None
    pending_start: Optional[float] = None
    prev_sec: Optional[float] = None

    for val, desc, ev_is_frame, lineno in raw_events:
        sec = (val / fps) if ev_is_frame else val
        if prev_sec is not None and sec < prev_sec - 1.0:
            warnings.append(
                f"{real_path.name}:{lineno}: timestamp {fmt_clock(sec)} goes backwards "
                f"(after {fmt_clock(prev_sec)}): '{desc}'"
            )
        prev_sec = sec

        low = desc.lower()

        # Pre-roll boundary: previous program/episode/movie ends, new starts
        if re.search(r"\bnew\s+(program|episode|movie)\s+start", low) or (
            re.search(r"\bprev(ious)?\s+(program|episode|movie)\s+(end|stop)", low)
        ):
            if sec > 1.0:
                breaks.append(GTBreak(start=0.0, end=sec, kind="preroll", optional=True))
            pending_promo = None
            pending_start = None
            continue

        # Post-roll: current program/episode/movie ends -> EOF
        if re.search(r"\b(program|episode|movie)\s+end", low) and not re.search(
            r"\bnew\s+", low
        ):
            end_s = total_secs if total_secs > sec else sec + 30.0
            breaks.append(GTBreak(start=sec, end=end_s, kind="postroll", optional=False))
            pending_promo = None
            pending_start = None
            continue

        # Promo start / end
        if "promo" in low:
            if "start" in low:
                pending_promo = sec
            elif "end" in low:
                pass
            continue

        # Commercial start (handles "comm start", "comm starts", "commercial", "commerical")
        if re.search(r"\bcomm(?:ercial|erical)?\b.*\bstart", low):
            pending_start = sec
            continue

        # Commercial end
        if re.search(r"\bcomm(?:ercial|erical)?\b.*\bend", low):
            if pending_start is not None:
                p_start = pending_promo if (
                    pending_promo is not None and 0.0 < (pending_start - pending_promo) <= 180.0
                ) else None
                if sec > pending_start:
                    breaks.append(
                        GTBreak(start=pending_start, end=sec, promo_start=p_start, kind="mid")
                    )
                else:
                    warnings.append(
                        f"{real_path.name}:{lineno}: ignoring inverted break "
                        f"{fmt_clock(pending_start)} -> {fmt_clock(sec)}"
                    )
                pending_start = None
                pending_promo = None
            else:
                warnings.append(
                    f"{real_path.name}:{lineno}: 'comm end' without matching 'comm start'"
                )
            continue

    return GroundTruth(path=real_path, is_frames=is_frames, breaks=breaks, warnings=warnings)


def parse_report_file(report_path: Path) -> ReportData:
    """
    Parse a report file generated by AICommDetector's writeBreakReport().
    Supports both sectioned reports ([Stage 1] / [Stage 2]) and legacy flat reports.
    """
    text = report_path.read_text(encoding="utf-8", errors="replace")
    version = "unknown"
    branch = "unknown"
    video_file = ""
    fps: Optional[float] = None
    total_frames = 0
    elapsed_sec: Optional[float] = None
    bug_learned = "?"

    stage1_breaks: Optional[List[DetBreak]] = None
    stage2_breaks: Optional[List[DetBreak]] = None
    flat_breaks: List[DetBreak] = []

    current_section: Optional[str] = None
    cur_start: Optional[Tuple[float, int]] = None

    for line in text.splitlines():
        s = line.strip()
        if s.startswith("MythTV Version:"):
            version = s.split(":", 1)[1].strip()
        elif s.startswith("MythTV Branch:"):
            branch = s.split(":", 1)[1].strip()
        elif s.startswith("File:"):
            video_file = s.split(":", 1)[1].strip()
        elif s.startswith("FPS:"):
            try:
                fps = float(s.split(":", 1)[1].strip())
            except ValueError:
                pass
        elif s.startswith("Total frames:"):
            try:
                total_frames = int(s.split(":", 1)[1].strip())
            except ValueError:
                pass
        elif s.startswith("Elapsed:"):
            m = re.search(r"([0-9.]+)", s)
            if m:
                elapsed_sec = float(m.group(1))
        elif s.startswith("Bug learned:"):
            bug_learned = s.split(":", 1)[1].strip()
        elif re.fullmatch(r"\[Stage\s*1\]", s, re.IGNORECASE):
            current_section = "stage1"
            if stage1_breaks is None:
                stage1_breaks = []
            cur_start = None
        elif re.fullmatch(r"\[Stage\s*2\]", s, re.IGNORECASE):
            current_section = "stage2"
            if stage2_breaks is None:
                stage2_breaks = []
            cur_start = None
        else:
            m = re.match(
                r"^(\d+(?::\d{2}){1,2}\.\d+)\s+frame\s+(\d+)\s*-\s*comm\s+(starts|ends)",
                s,
            )
            if m:
                t_sec = parse_timestamp(m.group(1))
                frm = int(m.group(2))
                kind = m.group(3)
                if t_sec is not None:
                    if kind == "starts":
                        cur_start = (t_sec, frm)
                    elif kind == "ends" and cur_start is not None:
                        db = DetBreak(
                            start_sec=cur_start[0],
                            end_sec=t_sec,
                            start_frame=cur_start[1],
                            end_frame=frm,
                        )
                        if current_section == "stage1" and stage1_breaks is not None:
                            stage1_breaks.append(db)
                        elif current_section == "stage2" and stage2_breaks is not None:
                            stage2_breaks.append(db)
                        else:
                            flat_breaks.append(db)
                        cur_start = None

    if stage2_breaks is not None:
        final_breaks = stage2_breaks
    elif stage1_breaks is not None:
        final_breaks = stage1_breaks
    else:
        final_breaks = flat_breaks

    # Fallback FPS inference from detected break frame/time ratios
    if fps is None:
        sample_breaks = final_breaks or (stage1_breaks or [])
        ratios = [
            b.end_frame / b.end_sec
            for b in sample_breaks
            if b.end_sec > 30.0 and b.end_frame > 100
        ]
        if ratios:
            ratios.sort()
            fps = ratios[len(ratios) // 2]

    return ReportData(
        path=report_path,
        version=version,
        branch=branch,
        video_file=video_file,
        fps=fps,
        total_frames=total_frames,
        elapsed_sec=elapsed_sec,
        bug_learned=bug_learned,
        stage1_breaks=stage1_breaks,
        breaks=final_breaks,
    )


# ---------------------------------------------------------------------------
# Evaluation & comparison
# ---------------------------------------------------------------------------

def evaluate_breaks(
    gt: GroundTruth,
    det_breaks: List[DetBreak],
    stage: str,
    overshoot_tol: float = 2.0,
) -> EvalResult:
    """Match detected breaks to ground-truth breaks and compute accuracy score."""
    used_det = set()
    matches: List[BreakMatch] = []

    for g in gt.breaks:
        best_idx: Optional[int] = None
        best_overlap = 0.0
        for idx, d in enumerate(det_breaks):
            if idx in used_det:
                continue
            ov = min(g.end, d.end_sec) - max(g.promo_start or g.start, d.start_sec)
            if ov > best_overlap:
                best_overlap = ov
                best_idx = idx

        if best_idx is not None and best_overlap > 0.0:
            used_det.add(best_idx)
            d = det_breaks[best_idx]
            raw_start_delta = d.start_sec - g.start

            # If a leading promo exists, landing anywhere in [promo_start, comm_start]
            # counts as 0s start error.
            if g.promo_start is not None:
                if g.promo_start <= d.start_sec <= g.start:
                    start_err = 0.0
                elif d.start_sec < g.promo_start:
                    start_err = g.promo_start - d.start_sec
                else:
                    start_err = d.start_sec - g.start
            else:
                start_err = abs(raw_start_delta)

            if g.kind == "postroll":
                end_delta = 0.0
                is_os = False
            else:
                end_delta = d.end_sec - g.end
                is_os = end_delta > overshoot_tol

            matches.append(
                BreakMatch(
                    gt=g,
                    det=d,
                    start_err=start_err,
                    raw_start_delta=raw_start_delta,
                    end_delta=end_delta,
                    is_overshoot=is_os,
                )
            )
        else:
            matches.append(BreakMatch(gt=g, det=None))

    false_positives = [
        d for idx, d in enumerate(det_breaks) if idx not in used_det
    ]

    missed = [m for m in matches if m.det is None and not m.gt.optional]
    matched = [m for m in matches if m.det is not None]

    overshoots = [m for m in matched if m.is_overshoot]
    overshoot_secs = sum(m.end_delta for m in overshoots)
    max_overshoot = max((m.end_delta for m in overshoots), default=0.0)

    start_errs = [m.start_err for m in matched if m.gt.kind != "preroll"]
    end_errs = [abs(m.end_delta) for m in matched if m.gt.kind != "postroll"]
    mean_start_err = (sum(start_errs) / len(start_errs)) if start_errs else 0.0
    mean_end_err = (sum(end_errs) / len(end_errs)) if end_errs else 0.0

    # Composite penalty score (lower is better; overshoots and misses weighted heavily)
    score = (
        len(missed) * 100.0
        + len(false_positives) * 80.0
        + len(overshoots) * 40.0
        + overshoot_secs * 3.0
        + sum(start_errs) * 0.5
        + sum(end_errs) * 1.0
    )

    return EvalResult(
        stage=stage,
        matches=matches,
        false_positives=false_positives,
        missed_count=len(missed),
        overshoot_count=len(overshoots),
        overshoot_secs=overshoot_secs,
        mean_start_err=mean_start_err,
        mean_end_err=mean_end_err,
        max_overshoot=max_overshoot,
        score=score,
    )


def classify_verdict(cur: Optional[EvalResult], prev: Optional[EvalResult]) -> str:
    if cur is None:
        return "N/A"
    if prev is None:
        return "NEW"
    delta = cur.score - prev.score
    if abs(delta) < 0.5:
        return "UNCHANGED"
    return "IMPROVED" if delta < 0 else "REGRESSED"


# ---------------------------------------------------------------------------
# Discovery & Runner
# ---------------------------------------------------------------------------

def find_work_cases(work_dir: Path, only: Optional[List[str]]) -> List[Tuple[str, Path, Path]]:
    """
    Find (episode_name, case_dir, real_path) under work_dir.
    The subdirectory name is the episode name; the .real file inside may have
    either the episode name or a MythTV recording filename (e.g. 40091_20260905051000.real).
    """
    cases: List[Tuple[str, Path, Path]] = []
    if not work_dir.is_dir():
        return cases

    only_set = set(only) if only else None
    for entry in sorted(work_dir.iterdir()):
        if not entry.is_dir():
            continue
        base = entry.name
        if only_set is not None and base not in only_set:
            continue

        candidates = [
            entry / f"{base}.real",
            entry / f"{base}.ts.real",
        ]
        real_path = next((p for p in candidates if p.is_file()), None)
        if real_path is None:
            reals = sorted(entry.glob("*.real"))
            if len(reals) == 1:
                real_path = reals[0]
            elif len(reals) > 1:
                print(
                    f"[WARN] {base}: multiple *.real files found; using {reals[0].name}",
                    file=sys.stderr,
                )
                real_path = reals[0]

        if real_path is not None:
            cases.append((base, entry, real_path))
    return cases


def build_video_index(video_dir: Path) -> Dict[str, Path]:
    """
    Recursively index video files under video_dir (e.g. /mythtv/1/TV, /mythtv/2/TV).
    Maps video stem -> Path, preferring earlier extensions in VIDEO_EXTS.
    """
    index: Dict[str, Path] = {}
    if not video_dir.is_dir():
        return index

    ext_rank = {ext: i for i, ext in enumerate(VIDEO_EXTS)}
    for root, dirs, files in os.walk(video_dir, followlinks=True):
        dirs.sort()
        for fname in sorted(files):
            low = fname.lower()
            ext = next((e for e in VIDEO_EXTS if low.endswith(e)), None)
            if ext is None:
                continue
            stem = fname[: -len(ext)]
            full = Path(root) / fname
            existing = index.get(stem)
            if existing is None or ext_rank[ext] < ext_rank.get(existing.suffix.lower(), 99):
                index[stem] = full
    return index


def find_video_file(
    video_index: Dict[str, Path],
    video_stem: str,
    episode_name: str,
    fallback_dir: Optional[Path] = None,
) -> Optional[Path]:
    """
    Locate the video file by .real stem first (e.g. 40091_20260905051000.ts),
    falling back to episode_name, checking the recursive video index and
    optionally the case working directory.
    """
    stems = [video_stem]
    if episode_name != video_stem:
        stems.append(episode_name)

    for stem in stems:
        if stem in video_index:
            return video_index[stem]

    if fallback_dir and fallback_dir.is_dir():
        for stem in stems:
            for ext in VIDEO_EXTS:
                p = fallback_dir / f"{stem}{ext}"
                if p.is_file():
                    return p
    return None


def find_existing_reports(case_dir: Path) -> List[Path]:
    """
    Return existing *.report files in case_dir sorted oldest-to-newest
    by filesystem modification time (st_mtime).
    """
    found = [p for p in case_dir.glob("*.report") if p.is_file()]
    return sorted(found, key=lambda p: (p.stat().st_mtime, p.name))


def resolve_tsv_path(case_dir: Path, episode_name: str, video_stem: str) -> Path:
    """Use an existing .tsv (matching episode_name or video_stem), else default to episode_name.tsv."""
    ep_tsv = case_dir / f"{episode_name}.tsv"
    if ep_tsv.is_file() or video_stem == episode_name:
        return ep_tsv
    vid_tsv = case_dir / f"{video_stem}.tsv"
    if vid_tsv.is_file():
        return vid_tsv
    return ep_tsv


def run_mythcommflag(
    args: argparse.Namespace,
    episode_name: str,
    case_dir: Path,
    tsv_path: Path,
    video_path: Path,
    report_path: Path,
) -> Tuple[int, float, str]:
    """Invoke mythcommflag in either Stage 1+2 or Stage 2 replay mode."""
    sheets_dir = case_dir / "sheets"

    if not args.no_dump_sheets and not args.keep_sheets and sheets_dir.exists():
        shutil.rmtree(sheets_dir)

    env = os.environ.copy()
    env["AICOMMFLAG_REPORT"] = str(report_path)
    if not args.no_dump_sheets:
        sheets_dir.mkdir(parents=True, exist_ok=True)
        env["AICOMMFLAG_DUMP_SHEETS"] = str(sheets_dir)
    else:
        env.pop("AICOMMFLAG_DUMP_SHEETS", None)

    run_stage1 = args.stage1 or not tsv_path.is_file()
    mode = "stage1+2" if run_stage1 else "replay"

    cmd = [
        args.mythcommflag,
        "-v", "commflag",
        "--method", "ai",
        "--file", str(video_path),
        "--skipdb",
    ]
    if run_stage1:
        env.pop("AICOMMFLAG_REPLAY", None)
        cmd += ["--outputmethod", "full", "--outputfile", str(tsv_path)]
    else:
        env["AICOMMFLAG_REPLAY"] = str(tsv_path)

    cmd += [
        "-O", f"AICommDetectOllamaEnable={1 if args.ollama else 0}",
        "-O", f"AICommDetectOllamaUrl={args.ollama_url}",
        "-O", f"AICommDetectOllamaModel={args.ollama_model}",
        "-O", f"AICommDetectOllamaPromptFile={args.ollama_prompt}",
    ]
    if args.logpath:
        log_dir = Path(args.logpath).expanduser()
        log_dir.mkdir(parents=True, exist_ok=True)
        cmd += ["--logpath", str(log_dir)]

    if args.extra_arg:
        cmd += args.extra_arg

    if args.dry_run:
        env_prefix = f"AICOMMFLAG_REPORT={report_path}"
        if not args.no_dump_sheets:
            env_prefix += f" AICOMMFLAG_DUMP_SHEETS={sheets_dir}"
        if not run_stage1:
            env_prefix += f" AICOMMFLAG_REPLAY={tsv_path}"
        print(f"[DRY-RUN {mode}] {env_prefix} {' '.join(cmd)}")
        return (0, 0.0, mode)

    print(f"==> [{episode_name}] Running mythcommflag ({mode}) on {video_path.name} ...", flush=True)
    t0 = time.monotonic()
    proc = subprocess.run(cmd, env=env)
    elapsed = time.monotonic() - t0
    return (proc.returncode, elapsed, mode)


# ---------------------------------------------------------------------------
# Report formatting
# ---------------------------------------------------------------------------

def _fmt_metrics(label: str, ev: EvalResult) -> str:
    return (
        f"  {label:<10}: score={ev.score:5.1f}, missed={ev.missed_count}, "
        f"FP={len(ev.false_positives)}, overshoots={ev.overshoot_count} "
        f"({ev.overshoot_secs:.1f}s, max {ev.max_overshoot:.1f}s), "
        f"meanStartErr={ev.mean_start_err:.1f}s, meanEndErr={ev.mean_end_err:.1f}s"
    )


def _fmt_match_lines(ev: EvalResult) -> List[str]:
    out: List[str] = []
    for idx, m in enumerate(ev.matches, start=1):
        tag = f"GT #{idx} ({m.gt.kind})"
        gt_span = f"{fmt_clock(m.gt.start)} -> {fmt_clock(m.gt.end)}"
        if m.gt.promo_start is not None:
            gt_span = f"[{fmt_clock(m.gt.promo_start)}..{fmt_clock(m.gt.start)}] -> {fmt_clock(m.gt.end)}"
        if m.det is None:
            note = "MISSED (optional)" if m.gt.optional else "MISSED"
            out.append(f"    {tag:<16} {gt_span:<34} | {note}")
        else:
            det_span = f"{fmt_clock(m.det.start_sec)} -> {fmt_clock(m.det.end_sec)}"
            os_flag = " OVERSHOOT!" if m.is_overshoot else ""
            out.append(
                f"    {tag:<16} {gt_span:<34} | {det_span:<25} "
                f"(startErr={m.start_err:5.1f}s, endΔ={m.end_delta:+6.1f}s){os_flag}"
            )
    for fp in ev.false_positives:
        out.append(
            f"    FALSE POS        {'':<34} | "
            f"{fmt_clock(fp.start_sec)} -> {fmt_clock(fp.end_sec)}"
        )
    return out


def format_case_details(
    episode_name: str,
    s1_verdict: str,
    s2_verdict: str,
    cur_rep: ReportData,
    prev_rep: Optional[ReportData],
    cur_s1: Optional[EvalResult],
    prev_s1: Optional[EvalResult],
    cur_s2: EvalResult,
    prev_s2: Optional[EvalResult],
    gt: GroundTruth,
    mode: str,
    wall_sec: Optional[float],
    show_stage1_breaks: bool,
) -> str:
    lines: List[str] = []
    wall_str = f", wall={wall_sec:.1f}s" if wall_sec is not None else ""
    bug_str = f", bug={cur_rep.bug_learned}" if cur_rep.bug_learned != "?" else ""
    lines.append(
        f"=== {episode_name} [S1:{s1_verdict} | S2:{s2_verdict}] ({mode}{bug_str}{wall_str}) ==="
    )
    lines.append(f"  Current : {cur_rep.path.name} (ver={cur_rep.version})")
    if prev_rep is not None:
        lines.append(f"  Previous: {prev_rep.path.name} (ver={prev_rep.version})")

    for w in gt.warnings:
        lines.append(f"  WARNING : {w}")

    if cur_s1 is not None:
        lines.append(_fmt_metrics("Stage 1", cur_s1))
        if prev_s1 is not None:
            lines.append(_fmt_metrics("Prev S1", prev_s1))
    lines.append(_fmt_metrics("Stage 2", cur_s2))
    if prev_s2 is not None:
        lines.append(_fmt_metrics("Prev S2", prev_s2))

    if cur_s1 is not None and (show_stage1_breaks or s1_verdict == "REGRESSED"):
        lines.append("  [Stage 1 breaks]")
        lines.extend(_fmt_match_lines(cur_s1))

    lines.append("  [Stage 2 / Final breaks]")
    lines.extend(_fmt_match_lines(cur_s2))
    return "\n".join(lines)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def build_arg_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description="Run and regression-test MythTV AI commercial detection across .real datasets."
    )
    p.add_argument(
        "--video",
        type=Path,
        default=Path("."),
        help="Base directory to search recursively for video *.ts files (default: current directory)",
    )
    p.add_argument(
        "--work",
        type=Path,
        default=Path("."),
        help="Directory containing per-episode subdirectories with .real/.tsv/.report/sheets (default: current directory)",
    )
    p.add_argument(
        "--stage1",
        action="store_true",
        default=False,
        help="Force Stage 1 decode+inference even if .tsv already exists",
    )
    p.add_argument(
        "--show-stage1",
        action="store_true",
        default=False,
        help="Always print per-break Stage 1 breakdown in the detail section (otherwise shown on S1 regression)",
    )
    p.add_argument(
        "--only",
        nargs="+",
        help="Run only the specified episode names (subdirectory names)",
    )
    p.add_argument(
        "--compare-only",
        action="store_true",
        help="Do not invoke mythcommflag; compare the latest two .report files in each subdirectory",
    )
    p.add_argument(
        "--baseline",
        type=str,
        default=None,
        help="Substring to pick a specific previous .report filename as baseline (e.g. a git version/hash)",
    )
    p.add_argument(
        "--mythcommflag",
        default="mythcommflag",
        help="Path to mythcommflag executable (default: mythcommflag)",
    )
    p.add_argument(
        "--no-ollama",
        dest="ollama",
        action="store_false",
        default=True,
        help="Disable Stage 2 Ollama verification (AICommDetectOllamaEnable=0)",
    )
    p.add_argument(
        "--ollama-url",
        default="http://localhost:11434",
        help="Ollama endpoint URL (default: http://localhost:11434)",
    )
    p.add_argument(
        "--ollama-model",
        default="qwen3.5:9b",
        help="Ollama vision model name (default: qwen3.5:9b)",
    )
    p.add_argument(
        "--ollama-prompt",
        default="/home/mythtv/etc/OllamaPrompt-YTTV.ini",
        help="Path to Stage 2 Ollama prompt INI file",
    )
    p.add_argument(
        "--logpath",
        default="~/log",
        help="Directory for mythcommflag logs (default: ~/log; pass '' to disable)",
    )
    p.add_argument(
        "--no-dump-sheets",
        action="store_true",
        help="Do not set AICOMMFLAG_DUMP_SHEETS",
    )
    p.add_argument(
        "--keep-sheets",
        action="store_true",
        help="Keep existing files in <work>/<episode>/sheets before running",
    )
    p.add_argument(
        "--overshoot-tol",
        type=float,
        default=2.0,
        help="Seconds past ground-truth break end counted as an overshoot (default: 2.0)",
    )
    p.add_argument(
        "--fps",
        type=float,
        default=59.94,
        help="Fallback FPS for frame-based .real files if not present in report/TSV (default: 59.94)",
    )
    p.add_argument(
        "--summary",
        type=Path,
        default=None,
        help="Write summary test report to this path (default: <work>/aicommflag-summary-<version>.report)",
    )
    p.add_argument(
        "--dry-run",
        action="store_true",
        help="Print commands that would be executed without running mythcommflag",
    )
    p.add_argument(
        "--extra-arg",
        action="append",
        help="Extra argument passed through to mythcommflag (repeatable)",
    )
    return p


def main(argv: Optional[List[str]] = None) -> int:
    args = build_arg_parser().parse_args(argv)
    work_dir = args.work.expanduser().resolve()
    video_dir = args.video.expanduser().resolve()

    cases = find_work_cases(work_dir, args.only)
    if not cases:
        print(f"No subdirectories with *.real files found under {work_dir}", file=sys.stderr)
        return 1

    bin_ver, bin_branch = get_mythtv_version(args.mythcommflag)
    safe_ver = sanitize_version_for_filename(bin_ver)

    video_index: Dict[str, Path] = {}
    if not args.compare_only:
        video_index = build_video_index(video_dir)

    summary_rows: List[Tuple[str, str, str, str, str, str]] = []
    detail_blocks: List[str] = []
    any_regression = False

    for episode_name, case_dir, real_path in cases:
        video_stem = video_stem_from_real(real_path)
        tsv_path = resolve_tsv_path(case_dir, episode_name, video_stem)
        existing_reports = find_existing_reports(case_dir)

        mode = "compare-only"
        wall_sec: Optional[float] = None
        cur_report_path: Optional[Path] = None
        prev_report_path: Optional[Path] = None

        if args.compare_only:
            if not existing_reports:
                print(f"[SKIP] {episode_name}: no existing .report files found", file=sys.stderr)
                continue
            cur_report_path = existing_reports[-1]
            prior = existing_reports[:-1]
        else:
            video_path = find_video_file(
                video_index, video_stem, episode_name, fallback_dir=case_dir
            )
            if video_path is None:
                print(
                    f"[SKIP] {episode_name}: video file '{video_stem}' not found under {video_dir} "
                    f"(checked {', '.join(VIDEO_EXTS)})",
                    file=sys.stderr,
                )
                continue

            cur_report_path = case_dir / f"{episode_name}.{safe_ver}.report"
            # Exclude cur_report_path so re-running the same version compares
            # against the previous distinct report instead of the overwritten file.
            prior = [p for p in existing_reports if p.resolve() != cur_report_path.resolve()]

            rc, wall_sec, mode = run_mythcommflag(
                args, episode_name, case_dir, tsv_path, video_path, cur_report_path
            )
            if args.dry_run:
                continue
            if rc != 0:
                print(
                    f"[WARN] {episode_name}: mythcommflag exited with code {rc}",
                    file=sys.stderr,
                )
            if not cur_report_path.is_file():
                print(
                    f"[ERR] {episode_name}: expected report '{cur_report_path}' was not created",
                    file=sys.stderr,
                )
                continue

        if args.baseline and prior:
            matched_base = [p for p in prior if args.baseline in p.name]
            prev_report_path = matched_base[-1] if matched_base else None
        elif prior:
            prev_report_path = prior[-1]

        cur_rep = parse_report_file(cur_report_path)
        if cur_rep.version == "unknown":
            cur_rep.version = bin_ver
            cur_rep.branch = bin_branch

        prev_rep = parse_report_file(prev_report_path) if prev_report_path else None

        fps = (
            cur_rep.fps
            or infer_fps_from_tsv(tsv_path)
            or args.fps
        )
        total_secs = (cur_rep.total_frames / fps) if cur_rep.total_frames > 0 else 0.0
        gt = parse_real_file(real_path, fps=fps, total_secs=total_secs)

        cur_s1 = (
            evaluate_breaks(gt, cur_rep.stage1_breaks, "stage1", overshoot_tol=args.overshoot_tol)
            if cur_rep.stage1_breaks is not None
            else None
        )
        prev_s1 = (
            evaluate_breaks(gt, prev_rep.stage1_breaks, "stage1", overshoot_tol=args.overshoot_tol)
            if (prev_rep is not None and prev_rep.stage1_breaks is not None)
            else None
        )

        cur_s2 = evaluate_breaks(gt, cur_rep.breaks, "stage2", overshoot_tol=args.overshoot_tol)
        prev_s2 = (
            evaluate_breaks(gt, prev_rep.breaks, "stage2", overshoot_tol=args.overshoot_tol)
            if prev_rep is not None
            else None
        )

        s1_verdict = classify_verdict(cur_s1, prev_s1)
        s2_verdict = classify_verdict(cur_s2, prev_s2)
        if s1_verdict == "REGRESSED" or s2_verdict == "REGRESSED":
            any_regression = True

        if cur_s1 is None:
            s1_col = "N/A"
        elif prev_s1 is not None:
            s1_col = f"{s1_verdict} ({prev_s1.score:.1f}->{cur_s1.score:.1f})"
        else:
            s1_col = f"{s1_verdict} ({cur_s1.score:.1f})"

        if prev_s2 is not None:
            s2_col = f"{s2_verdict} ({prev_s2.score:.1f}->{cur_s2.score:.1f})"
        else:
            s2_col = f"{s2_verdict} ({cur_s2.score:.1f})"

        os_col = f"{cur_s2.overshoot_count} ({cur_s2.overshoot_secs:.1f}s)"
        miss_fp_col = f"{cur_s2.missed_count} / {len(cur_s2.false_positives)}"
        summary_rows.append((episode_name, cur_rep.bug_learned,
                             s1_col, s2_col, os_col, miss_fp_col))
        detail_blocks.append(
            format_case_details(
                episode_name,
                s1_verdict,
                s2_verdict,
                cur_rep,
                prev_rep,
                cur_s1,
                prev_s1,
                cur_s2,
                prev_s2,
                gt,
                mode,
                wall_sec,
                args.show_stage1,
            )
        )

    if args.dry_run:
        return 0

    header_lines = [
        f"AI Commflag Regression Report - {dt.datetime.now().strftime('%Y-%m-%d %H:%M:%S')}",
        f"MythTV Version : {bin_ver}",
        f"MythTV Branch  : {bin_branch}",
        f"Work Dir       : {work_dir}",
        f"Video Dir      : {video_dir}",
        "",
        f"{'Recording':<28} {'Bug':<4} {'Stage 1':<24} {'Stage 2 (Final)':<24} {'S2 Overshoots':<14} {'S2 Miss/FP'}",
        "-" * 107,
    ]
    for rec, bug_col, s1_col, s2_col, os_col, miss_fp_col in summary_rows:
        header_lines.append(
            f"{rec:<28} {bug_col:<4} {s1_col:<24} {s2_col:<24} {os_col:<14} {miss_fp_col}"
        )

    full_report = "\n".join(header_lines) + "\n\n" + "\n\n".join(detail_blocks) + "\n"
    print("\n" + full_report)

    summary_path = args.summary or (work_dir / f"aicommflag-summary-{safe_ver}.report")
    summary_path.write_text(full_report, encoding="utf-8")
    print(f"Summary written to: {summary_path}")

    return 2 if any_regression else 0


if __name__ == "__main__":
    sys.exit(main())
