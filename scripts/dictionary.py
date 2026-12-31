"""Build the read-only EN-RU database. Only needed for a fresh build."""
import argparse
import gzip
import json
import re
import sqlite3
import sys
import urllib.request
from contextlib import closing
from pathlib import Path

SOURCE = "https://kaikki.org/ruwiktionary/raw-wiktextract-data.jsonl.gz"

def clean(s):
    return " ".join(s.replace("’", "'").replace("\u0301", "").lower().split())

def entries(stream):
    for line in stream:
        if b'"lang_code": "en"' not in line and b'"lang_code":"en"' not in line:
            continue
        data = json.loads(line)
        if data.get("lang_code") == "en" and data.get("word"):
            yield data

def build(db, stream):
    db.executescript("""
        CREATE TABLE entries(term TEXT PRIMARY KEY, meanings TEXT NOT NULL) WITHOUT ROWID;
        CREATE TABLE forms(form TEXT, lemma TEXT, PRIMARY KEY(form, lemma)) WITHOUT ROWID;
        CREATE TABLE sources(term TEXT, title TEXT, PRIMARY KEY(term,title)) WITHOUT ROWID;
    """)
    values = {}
    for item in entries(stream):
        key = clean(item["word"])
        if not key or len(key) > 100:
            continue
        for sense in item.get("senses", []):
            for gloss in sense.get("glosses", []):
                gloss = re.sub(r"\s+\(\)", "", " ".join(gloss.split()))
                if not gloss or gloss in ("?", "—"):
                    continue
                values.setdefault(key, {})[gloss] = None
        if key not in values:
            continue
        db.execute("INSERT OR IGNORE INTO sources VALUES (?,?)", (key,item["word"]))
        for f in item.get("forms", []):
            form = clean(f.get("form",""))
            if form and form!=key and form.isascii() and form.isalpha():
                db.execute("INSERT OR IGNORE INTO forms VALUES (?,?)", (form,key))
    # Original notes for common phrases missing from this snapshot.
    for term, meaning in {
        "run out of":"израсходовать весь запас чего-либо, остаться без чего-либо",
        "be in charge of":"руководить, отвечать за что-либо",
        "level up":"повысить уровень персонажа или навыка",
    }.items():
        values.setdefault(term, {})[meaning] = None
    if "give up" not in values or "bank" not in values:
        raise ValueError("Incomplete EN-RU input")
    db.executemany("INSERT INTO entries VALUES (?,?)",
                   ((k,"\n".join(g)) for k,g in sorted(values.items())))
    db.commit()
    print(len(values), "entries,", db.execute("SELECT count(*) FROM forms").fetchone()[0], "word forms")

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", type=Path, help="Local ru Wiktextract .jsonl.gz dump")
    ap.add_argument("--out", type=Path, default=Path("build/en-ru.db"))
    args = ap.parse_args()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    tmp = args.out.with_suffix(".db.tmp")
    if tmp.exists():
        sys.exit(f"Previous unfinished build at {tmp}. Choose a different --out.")
    with args.source.open("rb") if args.source else urllib.request.urlopen(SOURCE, timeout=120) as stream:
        with gzip.open(stream, "rb") as raw, closing(sqlite3.connect(tmp)) as db:
            build(db,raw)
    tmp.replace(args.out)
