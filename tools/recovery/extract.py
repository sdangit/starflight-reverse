"""Unpack the two historical archives into private build outputs."""
import csv
import hashlib
from html.parser import HTMLParser
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/recovery"


class Text(HTMLParser):
    def __init__(self):
        super().__init__()
        self.lines = []

    def handle_data(self, data):
        if data.strip():
            self.lines.append(data.strip())

    def handle_starttag(self, tag, attrs):
        if tag == "img":
            self.lines.append("[image link: " + dict(attrs).get("src", "?") + "]")


def extract():
    OUT.mkdir(exist_ok=True, parents=True)
    with (OUT / "inventory.csv").open("w", newline="") as fp:
        writer = csv.writer(fp,lineterminator="\n")
        writer.writerow(["path","kind","bytes","sha256","member"])
        for archive, prefix in [("SFFiles", ""), ("www.sonic.net","www.sonic.net/~sage/sf/")]:
            with ZipFile(ROOT/"webarchive"/(archive+".zip")) as z:
                for info in sorted(z.infolist(),key=lambda e:e.filename):
                    if info.is_dir():
                        continue
                    assert info.filename.startswith(prefix)
                    name = Path("sage" if prefix else "SFFiles") / info.filename[len(prefix):]
                    assert not name.is_absolute() and ".." not in name.parts
                    data = z.read(info)
                    raw = OUT/"raw"/name
                    raw.parent.mkdir(parents=True,exist_ok=True)
                    raw.write_bytes(data)
                    ext = name.suffix.lower()
                    if data.startswith(b"%PDF"):
                        kind = "scan"
                    elif ext in (".cmp",".blk") or (ext==".html" and not data.lstrip().startswith(b"<")):
                        kind = "blocks"
                    elif ext in (".html",".htm"):
                        kind = "html"
                    elif name.name.lower() in ("disys.txt","disys-public.txt"):
                        kind = "kernel"
                    else:
                        kind = "text"
                    writer.writerow([name,kind,len(data),hashlib.sha256(data).hexdigest(),info.filename])
                    if kind == "scan":
                        continue
                    if kind == "blocks":
                        # Keep all original row numbers, including empty lines.
                        lines = [data[i:i+64].decode("cp437").rstrip(" \0\r\n\x1a")
                                 for i in range(0,len(data),64)]
                        lines = [re.sub(r"[\x00-\x1f]", " ", x) for x in lines]
                    else:
                        s = data.decode("cp437").replace("\x1a","").replace("\0","")
                        if kind == "html":
                            parser = Text()
                            parser.feed(s)
                            s = "\n".join(parser.lines)
                        lines = [line.rstrip() for line in s.splitlines()]
                    txt = OUT/"text"/(str(name)+".txt")
                    txt.parent.mkdir(parents=True,exist_ok=True)
                    txt.write_text("\n".join(lines)+"\n",encoding="utf-8")


def scan():
    version = hashlib.sha256(Path(__file__).with_name('scan.swift').read_bytes()).hexdigest()
    for row in csv.DictReader((OUT/"inventory.csv").open()):
        if row["kind"] != "scan":
            continue
        name = row["path"]
        folder = OUT/"ocr"/(row["sha256"]+"-"+version[:12])
        folder.mkdir(parents=True,exist_ok=True)
        subprocess.run([OUT/"scan",OUT/"raw"/name,folder],check=True)
        print(name,len(list(folder.glob("*.json"))),flush=True)


if __name__ == "__main__":
    extract()
    scan()
