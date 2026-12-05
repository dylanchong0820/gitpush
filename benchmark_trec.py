"""Prepare TREC XML inputs and drive the C benchmark. All retrieval runs in C."""
import argparse
import re
from collections import defaultdict
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def records(path, tag):
    text = path.read_text(encoding="utf-8-sig").strip()
    if text.startswith("<?xml"):
        text = text.split("?>", 1)[1]
    return ET.fromstring("<records>" + text + "</records>").findall(".//" + tag)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("documents", "topics", "qrels", "report"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--k", required=True, type=int)
    parser.add_argument("--repeats", required=True, type=int)
    parser.add_argument("--qrel-ids", required=True, choices=("topic", "position"))
    args = parser.parse_args()
    if min(args.k, args.repeats) < 1:
        parser.error("K and repetitions must be positive")
    project = Path(__file__).resolve().parent
    executable = project / "search_engine.exe"
    if not executable.exists():
        executable = project / "search_engine"
    with tempfile.TemporaryDirectory() as temp:
        names = {}
        for doc in records(args.documents, "doc"):
            key = doc.findtext("docno").strip()
            if not key or key in names:
                raise ValueError(f"Missing or duplicate document ID: {key}")
            name = f"document_{len(names)}.txt"
            names[key] = name
            text = "\n".join((doc.findtext(tag) or "").strip() for tag in ("title", "text"))
            (Path(temp) / name).write_text(text, encoding="utf-8")
        topics = {}
        for position, row in enumerate(records(args.topics, "top"), 1):
            key = str(position) if args.qrel_ids == "position" else row.findtext("num").strip()
            query = " ".join(row.findtext("title").split())
            if not query or key in topics or len(query.encode()) > 1022:
                raise ValueError(f"Invalid topic {key}")
            topics[key] = query
        relevant = defaultdict(set)
        rows = 0
        for line in args.qrels.read_text().splitlines():
            if not line.strip():
                continue
            topic, _, doc, grade = line.split()
            if topic not in topics or doc not in names:
                raise ValueError(f"Unknown qrel ID: {topic}, {doc}")
            if int(grade) > 0:
                relevant[topic].add(names[doc])
            rows += 1
        if not topics or not names or not rows:
            raise ValueError("Empty corpus, topics or judgments")
        commands = ["1", temp, "2", "7", str(args.k), str(args.repeats)]
        for key, query in topics.items():
            commands.append(query)
            commands.extend("file:" + name for name in sorted(relevant[key]))
            commands.append("")
        commands.extend(["", "8"])
        run = subprocess.run([str(executable)], cwd=project, text=True,
                             input="\n".join(commands) + "\n", capture_output=True, check=True)
        if f"Queries evaluated: {len(topics)}\n" not in run.stdout or "Unknown ID." in run.stdout:
            raise RuntimeError("Incomplete benchmark: " + run.stderr + run.stdout[-500:])
        metrics = re.findall(r"(?:Linear scan|Hash index|Binary lookup): (\d+ matches), "
                             r"[\d.]+ ms/query, (P@[^\n]+)", run.stdout)
        if len(metrics) != 3 * len(topics) or any(
            a != b or b != c for a, b, c in zip(metrics[::3], metrics[1::3], metrics[2::3])
        ):
            raise RuntimeError("The methods disagree on match counts or retrieval quality.")
        with args.report.open("x", encoding="utf-8") as report:
            print(f"{len(names)} documents, {len(topics)} queries, {rows} qrels; "
                  f"K={args.k}, repetitions={args.repeats}, qrel IDs={args.qrel_ids}", file=report)
            report.write(run.stdout)


if __name__ == "__main__":
    main()
