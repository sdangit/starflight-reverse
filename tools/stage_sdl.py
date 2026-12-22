"""Stage a local SDL candidate from committed files, excluding local media."""
from hashlib import sha256
from pathlib import Path
import platform
from subprocess import check_output, run
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.1.0-rc.1"
FILES = ("dist/sdl/sf1/emulatesdl", "dist/sdl/sf2/emulatesdl",
         "tools/export_dos.py", "docs/media/starflight1.sha256", "docs/media/starflight2.sha256")


def main():
    if (platform.system(), platform.machine()) != ("Darwin", "arm64"):
        raise SystemExit("Stage on Apple Silicon using native Homebrew libraries.")
    rev = check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    name = f"starflight-sdl-{VERSION}-macos-arm64-{rev[:12]}"
    out = ROOT/"dist/releases"
    out.mkdir(parents=True, exist_ok=True)
    archive = out/(name+".zip")
    checksum = out/(archive.name+".sha256")
    if archive.exists() or checksum.exists():
        raise SystemExit(f"Already staged {name}. Keep existing candidates intact.")
    with TemporaryDirectory(dir=out) as tmp:
        work = Path(tmp)
        # Build without the checkout's generated objects or ignored inputs.
        run(["git", "archive", "--output", work/"source.tar", rev, "Makefile",
             "src", "starflt1-out", "starflt2-out", "docs/sdl/sdl-release.md", *FILES[2:]],
            cwd=ROOT, check=True)
        run(["tar", "-xf", "source.tar"], cwd=work, check=True)
        run(["make", "sdl"], cwd=work, check=True)
        for binary in FILES[:2]:
            run(["lipo", "-verify_arch", "arm64", binary], cwd=work, check=True)
            run(["codesign", "--verify", binary], cwd=work, check=True)
        candidate = work/archive.name
        with ZipFile(candidate, "x", ZIP_DEFLATED) as z:
            for path in FILES:
                z.write(work/path, f"{name}/{path}")
            z.write(work/"docs/sdl/sdl-release.md", f"{name}/README.md")
            z.writestr(f"{name}/VERSION.txt", f"SDL {VERSION}\nCommit {rev}\n")
            for game in (1, 2):
                z.writestr(f"{name}/starflt{game}-in/", b"")
        with ZipFile(candidate) as z:
            if z.testzip() is not None:
                raise SystemExit("ZIP integrity check failed")
        digest = sha256(candidate.read_bytes()).hexdigest()
        candidate.rename(archive)
        checksum.write_text(f"{digest}  {archive.name}\n")
    print(archive)
    print(checksum)


if __name__ == "__main__":
    main()
