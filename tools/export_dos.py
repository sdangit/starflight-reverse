"""Export one verified SDL save to a new directory for a matching DOS installation."""
import argparse
from contextlib import closing
from hashlib import sha256
from pathlib import Path
import sqlite3

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = Path.home() / "Library/Application Support/Starflight/SDL"


def export(game, directory, slot, generation, output):
    db = directory / f"sf{game}.sqlite3"
    with closing(sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True)) as con:
        row = con.execute("""
            SELECT id,parent,profile,baseline,a,b,sha_a,sha_b,seal FROM generations
            WHERE version=1 AND game=? AND slot=? AND
            id=coalesce(?,(SELECT generation FROM slots WHERE slot=?))
        """, (game, slot, generation, slot)).fetchone()
    if row is None:
        raise ValueError("No matching version 1 save")
    gen, parent, profile, baseline, a, b, ha, hb, seal = row
    suffix = "" if game == 1 else "2"
    names = [f"STARFLT{suffix}.COM", f"STAR{suffix}A.COM", f"STAR{suffix}B.COM"]
    manifest = ROOT / f"docs/media/starflight{game}.sha256"
    hashes = {path: digest for digest, path in
              (line.split(maxsplit=1) for line in manifest.read_text().splitlines() if line.strip())}
    expected = ":".join(hashes[f"starflt{game}-in/{name}"] for name in names)
    if baseline != expected or profile != ("sf1-ega-384" if game == 1 else "sf2-vga-3090"):
        raise ValueError("Unexpected media or timing profile")
    # Match the SDL v1 generation seal, including the parent and both images.
    metadata = f"1/{game}/{slot}/{gen}/{parent}/{profile}/{baseline}/256000/{ha}/362496/{hb}"
    if (len(a) != 256000 or len(b) != 362496 or sha256(a).hexdigest() != ha
            or sha256(b).hexdigest() != hb or sha256(metadata.encode()).hexdigest() != seal):
        raise ValueError("Save integrity check failed")
    target = output or ROOT / "build/dos-export" / f"sf{game}-slot{slot}-gen{gen}"
    target.mkdir(parents=True, exist_ok=False)
    for name, data in zip(names[1:], (a, b)):
        with (target / name).open("xb") as stream:
            stream.write(data)
        if (target / name).read_bytes() != data:
            raise OSError(f"Failed to verify {name}")
    print(f"SF{game} slot {slot} generation {gen} exported to {target}")
    print(f"Expected {names[0]} SHA-256 {expected[:64]}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=int, choices=(1, 2))
    parser.add_argument("--save-dir", type=Path, default=DEFAULT)
    parser.add_argument("--slot", type=int, default=1)
    parser.add_argument("--generation", type=int, help="Default is the current generation")
    parser.add_argument("--output", type=Path, help="New directory for the pair")
    args = parser.parse_args()
    try:
        export(args.game, args.save_dir, args.slot, args.generation, args.output)
    except (sqlite3.Error, OSError, ValueError) as error:
        parser.error(str(error))
