"""Read the save policy directly from the supplied SF1 GAME-OV variants."""
from pathlib import Path
from struct import unpack_from

MEDIA = Path(__file__).resolve().parents[1] / "starflt1-in"


def audit(path, origin, load, guard, clear, set_save, field, mount_b, flush, store):
    disk = path.read_bytes()

    # Addresses here point to Forth code fields, two bytes before the body.
    def body(addr, count):
        code, *tokens = unpack_from(f"<{count+1}H", disk, origin + addr)
        assert code == 0x224c, path
        return tokens

    assert disk[origin+load-6:origin+load] == b"LOAD.\xc7"
    calls = body(load, 11)
    assert calls[7] == guard and calls[10] == clear
    assert body(guard, 5) == [field, 0x0bae, 0x1307, 0x15fa, 44]
    assert disk[origin+guard+18:origin+guard+50] == b"\x1fGAME IN PROGRESS BUT NOT SAVED."
    zero, write, switch, zero2, write2, sync = body(clear, 6)
    assert (zero, switch, zero2, write2, sync) == (0x0f20, mount_b, 0x0f20, write, flush)
    assert body(write, 3) == [field, store, 0x1690]
    save = body(set_save, 15)
    assert save[4:6] == save[10:12] == [0x0f2e, write]
    assert save[-2:] == [flush, 0x1690]
    assert body(load+36, 5)[4] == set_save
    print(path.relative_to(MEDIA), "checks, clears and sets :SAVE")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    for folder in ("", "exodos", "exodos/state", "exodos/BACKUP",
                   "gog/STARFLT/PLAY", "gog/STARFLT/START"):
        audit(MEDIA/folder/"STARB.COM", 0x430d0, 0xee13, 0xe7b4, 0xed90, 0xed70,
              0x6eff, 0x701d, 0x7b4d, 0x6d76)
    for name in ("tdc/STARB.COM", "tdc/STARB.CO_", "tdc-a2/Starb.com"):
        audit(MEDIA/name, 0x42510, 0xedc4, 0xe822, 0xed45, 0xed25,
              0x70f5, 0x7227, 0x7d3a, 0x6f6c)
    audit(MEDIA/"tdc-a1/STARB.COM", 0x42510, 0xed55, 0xe824, 0xecc8, 0xeca8,
          0x70f5, 0x7227, 0x7d3a, 0x6f6c)
