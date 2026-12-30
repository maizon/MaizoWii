#!/usr/bin/env python3
"""RD-04: reproducible CA bundle update/check (offline, no network).

Usage:
  ca_bundle.py --check data/cacert.pem   validate + compare with the
                                         pin in include/net_trust.h
  ca_bundle.py --pin   novo-cacert.pem   validate a candidate bundle
                                         and print the pin constants
                                         to paste into net_trust.h

Updating the embedded bundle: download the official Mozilla bundle
from https://curl.se/ca/cacert.pem on a PC, run --pin on it, replace
data/cacert.pem, paste the constants, run the frente H test. The
build itself never downloads CA data (offline/vendor model).
"""
from pathlib import Path
import argparse, base64, datetime, hashlib, re, sys

ROOT = Path(__file__).resolve().parents[1]
MIN_CERTS = 50
MAX_BYTES = 1024 * 1024


def validate(data: bytes):
    """Mirror of mz_ca_pem_validate: returns (certs, date, error)."""
    if not data:
        return 0, None, "vazio"
    if len(data) > MAX_BYTES:
        return 0, None, "grande demais"
    # Root labels may carry non-ASCII names (e.g. TUBITAK); only the
    # PEM blocks themselves must be strict, which the checks below do.
    text = data.decode("utf-8", errors="replace")
    date = None
    m = re.search(r"Certificate data from Mozilla as of:\s*\w{3} (\w{3}) (\d+) "
                  r"[\d:]+ (\d{4})", text)
    if m:
        try:
            date = datetime.datetime.strptime(
                f"{m.group(1)} {m.group(2)} {m.group(3)}", "%b %d %Y").date()
        except ValueError:
            date = None
    if "-----BEGIN " in text.replace("-----BEGIN CERTIFICATE-----", ""):
        return 0, date, "bloco estranho (nao-CERTIFICATE)"
    blocks = re.findall(
        r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----",
        text, re.S)
    if text.count("-----BEGIN CERTIFICATE-----") != len(blocks):
        return 0, date, "truncado"
    if not blocks:
        return 0, date, "sem certificados"
    for body in blocks:
        compact = "".join(body.split())
        try:
            der = base64.b64decode(compact, validate=True)
        except Exception:
            return 0, date, "base64 invalido"
        if len(der) < 200 or der[0] != 0x30:
            return 0, date, "DER invalido"
        if der[1] < 0x80:
            declared, header = der[1], 2
        elif der[1] in (0x81, 0x82, 0x83):
            n = der[1] - 0x80
            declared = int.from_bytes(der[2:2 + n], "big")
            header = 2 + n
        else:
            return 0, date, "DER invalido"
        if header + declared != len(der):
            return 0, date, "DER truncado"
    return len(blocks), date, None



def pin_lines(data: bytes, certs: int, date) -> str:
    days = (date - datetime.date(1970, 1, 1)).days if date else -1
    return (f'#define MZ_CA_EMBEDDED_DATE "{date.isoformat() if date else "?"}"\n'
            f"#define MZ_CA_EMBEDDED_DAYS {days}L\n"
            f"#define MZ_CA_EMBEDDED_CERTS {certs}\n"
            f'#define MZ_CA_EMBEDDED_SHA256 "{hashlib.sha256(data).hexdigest()}"')


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", metavar="PEM")
    ap.add_argument("--pin", metavar="PEM")
    args = ap.parse_args(argv)
    path = args.check or args.pin
    if not path:
        ap.print_help()
        return 2
    data = Path(path).read_bytes()
    certs, date, error = validate(data)
    if error or certs < MIN_CERTS or date is None:
        print(f"RECUSADO: {error or f'{certs} certs/sem data Mozilla'} "
              f"({path})", file=sys.stderr)
        return 1
    age = (datetime.date.today() - date).days
    print(f"{path}: {certs} certificados, dados Mozilla de "
          f"{date.isoformat()} ({age} dias), sha256 "
          f"{hashlib.sha256(data).hexdigest()}")
    if age > 548:
        print("AVISO: bundle com mais de ~18 meses; atualize de "
              "https://curl.se/ca/cacert.pem")
    if args.pin:
        print(pin_lines(data, certs, date))
        return 0
    hdr = (ROOT / "include/net_trust.h").read_text()
    expected = pin_lines(data, certs, date)
    missing = [ln for ln in expected.splitlines() if ln not in hdr]
    if missing:
        print("PIN DIVERGE de include/net_trust.h:", file=sys.stderr)
        for ln in missing:
            print("  " + ln, file=sys.stderr)
        return 1
    print("pin confere com include/net_trust.h")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
