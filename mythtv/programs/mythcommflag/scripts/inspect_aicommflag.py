#!/usr/bin/env python3
"""MythTV AI Commercial Detection Visual QA Report Generator."""

import argparse
import base64
import html
import json
from pathlib import Path

MARK_COMM_START = 4
MARK_COMM_END = 5

HELP_EPILOG = """
Workflow — How to Generate Telemetry & Inspect Results:
-------------------------------------------------------
1. Run mythcommflag once on a recording (or file) to capture full Stage 1
   telemetry (.tsv) and optional Stage 2 Ollama contact sheets:

     AICOMMFLAG_DUMP_SHEETS=/tmp/sheets \\
     mythcommflag --method ai --file /path/to/recording.ts --skipdb \\
       --outputmethod full --outputfile /tmp/show.tsv \\
       -O AICommDetectOllamaEnable=1 \\
       -O AICommDetectOllamaUrl=http://localhost:11434 \\
       -O AICommDetectOllamaModel=qwen3.5:9b

   (Tip: For recordings managed in the MythTV database, replace
    `--file ... --skipdb` with `--chanid <ID> --starttime <YYYYMMDDHHMMSS>`.)

2. Fast-iterate Stage 2 prompts or Vision-LLM models without
   re-decoding the video by replaying the saved Stage 1 TSV:

     rm -rf /tmp/sheets && \\
     AICOMMFLAG_REPLAY=/tmp/show.tsv \\
     AICOMMFLAG_DUMP_SHEETS=/tmp/sheets \\
     mythcommflag --method ai --file /path/to/recording.ts --skipdb \\
       --outputmethod full --outputfile /tmp/show_s2.tsv \\
       -O AICommDetectOllamaEnable=1 \\
       -O AICommDetectOllamaModel=qwen3.5:9b

3. Generate a self-contained HTML report from the TSV and dumped sheets:

     python3 inspect_aicommflag.py \\
       --tsv /tmp/show.tsv \\
       --sheets /tmp/sheets \\
       -o /tmp/commflag_qa.html

4. Open the report in any web browser to inspect:

     xdg-open /tmp/commflag_qa.html
"""


def fmt_time(sec: float) -> str:
    m, s = divmod(max(0.0, sec), 60.0)
    h, m = divmod(int(m), 60)
    return f"{h:d}:{m:02d}:{s:04.1f}" if h else f"{m:02d}:{s:04.1f}"


def parse_tsv(tsv_path: Path):
    rows = []
    title = tsv_path.name
    with open(tsv_path, "r", encoding="utf-8", errors="replace") as f:
        for raw in f:
            line = raw.strip()
            if line.startswith("commercialBreakListFor:"):
                _, after = line.split(":", 1)
                title = after.strip()
                continue
            if not line or not line[:1].isdigit():
                continue
            cols = line.split("\t")
            if len(cols) < 9:
                continue

            it = iter(cols)
            frame = int(next(it))
            pts = float(next(it))
            cut = float(next(it))
            luma = float(next(it))
            mad = float(next(it))
            db = float(next(it))
            _ch = int(next(it))
            logo = float(next(it))
            if len(cols) >= 10:
                rating = float(next(it))
                mark = int(next(it))
            else:
                rating = 0.0
                mark = int(next(it))

            if rows and frame <= rows[-1]["frame"]:
                rows.clear()

            rows.append({
                "frame": frame, "pts": pts, "cut": cut, "luma": luma,
                "mad": mad, "db": db, "logo": logo, "rating": rating, "mark": mark,
            })
    return title, rows


def extract_breaks(rows):
    breaks = []
    cur_start = None
    for r in rows:
        if r["mark"] == MARK_COMM_START:
            cur_start = r
        elif r["mark"] == MARK_COMM_END and cur_start is not None:
            breaks.append({
                "start_frame": cur_start["frame"],
                "end_frame": r["frame"],
                "start_pts": cur_start["pts"],
                "end_pts": r["pts"],
                "dur": r["pts"] - cur_start["pts"],
            })
            cur_start = None
    return breaks


def downsample_by_second(rows):
    buckets = {}
    for r in rows:
        sec = int(r["pts"])
        b = buckets.get(sec)
        if b is None:
            buckets[sec] = {
                "s": sec, "cut": r["cut"], "logo_sum": r["logo"],
                "luma": r["luma"], "db": r["db"], "rating": r["rating"], "n": 1,
            }
        else:
            b["cut"] = max(b["cut"], r["cut"])
            b["logo_sum"] += r["logo"]
            b["luma"] = min(b["luma"], r["luma"])
            b["db"] = min(b["db"], r["db"])
            b["rating"] = max(b["rating"], r["rating"])
            b["n"] += 1

    return [
        {
            "s": b["s"],
            "cut": round(b["cut"], 3),
            "logo": round(b["logo_sum"] / b["n"], 3),
            "luma": round(b["luma"], 1),
            "db": round(b["db"], 1),
            "rating": round(b["rating"], 2),
        }
        for _, b in sorted(buckets.items())
    ]

def load_sheets(sheets_dir):
    cards = []
    if not sheets_dir or not sheets_dir.is_dir():
        return cards
    for jpath in sorted(sheets_dir.glob("*.json")):
        try:
            meta = json.loads(jpath.read_text(encoding="utf-8"))
        except Exception:
            continue
        img_path = jpath.with_suffix(".jpg")
        b64 = base64.b64encode(img_path.read_bytes()).decode("ascii") if img_path.is_file() else ""
        cards.append({"meta": meta, "img_b64": b64})
    return cards


HTML_DOC = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<title>MythTV AI CommFlag QA — __TITLE__</title>
<style>
  body { font-family: system-ui, sans-serif; background: #111827; color: #e5e7eb; margin: 24px; }
  h1, h2 { color: #f9fafb; margin-bottom: 8px; }
  .sub { color: #9ca3af; font-size: 14px; margin-bottom: 20px; }
  .panel { background: #1f2937; border: 1px solid #374151; border-radius: 8px; padding: 16px; margin-bottom: 20px; }
  canvas { width: 100%; height: 280px; display: block; cursor: crosshair; background: #0f172a; border-radius: 6px; }
  .legend { display: flex; gap: 18px; font-size: 13px; margin-top: 8px; color: #d1d5db; flex-wrap: wrap; }
  .dot { display: inline-block; width: 10px; height: 10px; border-radius: 2px; margin-right: 5px; }
  table { width: 100%; border-collapse: collapse; font-size: 14px; }
  th, td { text-align: left; padding: 8px 10px; border-bottom: 1px solid #374151; }
  th { color: #9ca3af; }
  .cards { display: grid; grid-template-columns: repeat(auto-fill, minmax(500px, 1fr)); gap: 16px; }
  .card { background: #111827; border: 1px solid #374151; border-radius: 8px; padding: 12px; }
  .card img { width: 100%; border-radius: 4px; border: 1px solid #4b5563; margin: 8px 0; }
  pre { background: #0f172a; padding: 8px; border-radius: 4px; overflow-x: auto; font-size: 12px; color: #93c5fd; margin: 4px 0 0; }
  .badge { background: #065f46; color: #d1fae5; padding: 2px 8px; border-radius: 999px; font-size: 12px; }
</style></head><body>
<h1>MythTV AI CommFlag QA Report</h1>
<div class="sub">__TITLE__ &bull; __SAMPLE_COUNT__ samples &bull; Duration: __DURATION__</div>
<div class="panel">
  <h2>Stage 1 Telemetry <span id="hoverInfo" style="font-size:13px;font-weight:normal;color:#93c5fd;margin-left:12px;"></span></h2>
  <canvas id="chart" width="1600" height="320"></canvas>
  <div class="legend">
    <span><i class="dot" style="background:rgba(239,68,68,0.28)"></i>Commercial Break</span>
    <span><i class="dot" style="background:#38bdf8"></i>Logo Score (0..1)</span>
    <span><i class="dot" style="background:#facc15"></i>Cut Prob (0..1)</span>
    <span><i class="dot" style="background:#a78bfa"></i>Dark+Silent (&lt;21 luma &amp; &lt;-60dB)</span>
  </div>
</div>
<div class="panel">
  <h2>Final Commercial Breaks (__BREAK_COUNT__)</h2>
  <table><thead><tr><th>#</th><th>Start</th><th>End</th><th>Duration</th><th>Frames</th></tr></thead>
  <tbody>__BREAK_ROWS__</tbody></table>
</div>
__STAGE2_SECTION__
<script>
const TL = __TIMELINE_JSON__;
const BREAKS = __BREAKS_JSON__;
const canvas = document.getElementById('chart');
const ctx = canvas.getContext('2d');
const maxSec = TL.length ? TL.at(-1).s : 1;

function fmt(s) {
  return Math.floor(s / 60) + ':' + String(Math.floor(s % 60)).padStart(2, '0');
}

function draw() {
  const W = canvas.width, H = canvas.height;
  ctx.clearRect(0, 0, W, H);
  ctx.fillStyle = 'rgba(239, 68, 68, 0.28)';
  for (const b of BREAKS) {
    const x0 = (b.start_pts / maxSec) * W, x1 = (b.end_pts / maxSec) * W;
    ctx.fillRect(x0, 0, Math.max(2, x1 - x0), H);
  }
  ctx.strokeStyle = '#1e293b';
  ctx.beginPath(); ctx.moveTo(0, H * 0.5); ctx.lineTo(W, H * 0.5); ctx.stroke();

  for (const r of TL) {
    const x = (r.s / maxSec) * W;
    if (r.cut >= 0.35) {
      ctx.strokeStyle = 'rgba(250, 204, 21, 0.65)';
      ctx.beginPath(); ctx.moveTo(x, H); ctx.lineTo(x, H - r.cut * (H * 0.88)); ctx.stroke();
    }
    if (r.luma < 21.0 && r.db < -60.0) {
      ctx.fillStyle = '#a78bfa';
      ctx.fillRect(x - 1.5, 4, 3, 14);
    }
  }
  ctx.strokeStyle = '#38bdf8'; ctx.lineWidth = 1.8; ctx.beginPath();
  TL.forEach((r, idx) => {
    const x = (r.s / maxSec) * W, y = H - 10 - r.logo * (H - 28);
    if (idx === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  });
  ctx.stroke();
}
draw();

canvas.addEventListener('mousemove', (ev) => {
  const rect = canvas.getBoundingClientRect();
  const sec = Math.round(((ev.clientX - rect.left) / rect.width) * maxSec);
  const r = TL.find(item => item.s >= sec);
  if (r) {
    document.getElementById('hoverInfo').textContent =
      `t=${fmt(r.s)} (${r.s}s) | cut=${r.cut} | logo=${r.logo} | luma=${r.luma} | db=${r.db}dB | rating=${r.rating}`;
  }
});
</script></body></html>
"""


def main() -> int:
    ap = argparse.ArgumentParser(
        prog="inspect_aicommflag.py",
        description=(
            "Build a self-contained interactive HTML QA report from MythTV AI "
            "commercial detection telemetry (.tsv) and optional Stage 2 Ollama "
            "contact-sheet dumps."
        ),
        epilog=HELP_EPILOG,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument(
        "--tsv", type=Path, required=True,
        help="Stage 1 telemetry TSV file generated with `--outputmethod full --outputfile <FILE>`",
    )
    ap.add_argument(
        "--sheets", type=Path, default=None,
        help="Optional directory written by `AICOMMFLAG_DUMP_SHEETS=<DIR>` during Stage 2",
    )
    ap.add_argument(
        "-o", "--output", type=Path, default=Path("commflag_qa.html"),
        help="Output HTML report path (default: ./commflag_qa.html)",
    )
    args = ap.parse_args()

    title, rows = parse_tsv(args.tsv)
    if not rows:
        raise SystemExit(f"Error: No telemetry rows found in '{args.tsv}'. Did you pass `--outputmethod full` to mythcommflag?")

    breaks = extract_breaks(rows)
    timeline = downsample_by_second(rows)
    cards = load_sheets(args.sheets)

    b_rows = "".join(
        f"<tr><td>{i}</td><td>{fmt_time(b['start_pts'])} ({b['start_pts']:.1f}s)</td>"
        f"<td>{fmt_time(b['end_pts'])} ({b['end_pts']:.1f}s)</td>"
        f"<td>{b['dur']:.1f}s</td><td>{b['start_frame']} &rarr; {b['end_frame']}</td></tr>"
        for i, b in enumerate(breaks, 1)
    ) or '<tr><td colspan="5">No commercial breaks flagged.</td></tr>'

    s2_html = ""
    if cards:
        items = []
        for c in cards:
            m = c["meta"]
            tag = html.escape(str(m.get("tag", "")))
            o_s = float(m.get("orig_seconds", 0.0))
            n_s = float(m.get("new_seconds", 0.0))
            d_s = float(m.get("delta_sec", 0.0))
            rep = html.escape(json.dumps(m.get("ollama_reply", {}), indent=2))
            img = f'<img src="data:image/jpeg;base64,{c["img_b64"]}">' if c["img_b64"] else ""
            items.append(
                f'<div class="card"><div><strong>{tag}</strong> '
                f'<span class="badge">{fmt_time(o_s)} &rarr; {fmt_time(n_s)} '
                f'(Δ {d_s:+.1f}s)</span></div>{img}<pre>{rep}</pre></div>'
            )
        s2_html = f'<div class="panel"><h2>Stage 2 Sheets ({len(cards)})</h2><div class="cards">{"".join(items)}</div></div>'

    doc = (
        HTML_DOC
        .replace("__TITLE__", html.escape(title))
        .replace("__SAMPLE_COUNT__", f"{len(rows):,}")
        .replace("__DURATION__", fmt_time(rows[-1]["pts"]))
        .replace("__BREAK_COUNT__", str(len(breaks)))
        .replace("__BREAK_ROWS__", b_rows)
        .replace("__STAGE2_SECTION__", s2_html)
        .replace("__TIMELINE_JSON__", json.dumps(timeline))
        .replace("__BREAKS_JSON__", json.dumps(breaks))
    )
    args.output.write_text(doc, encoding="utf-8")
    print(f"Wrote QA report to {args.output} ({len(breaks)} breaks, {len(cards)} Stage 2 sheets)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
