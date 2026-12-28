"""Checks on the PC what the chip check wrote in the car: does the signature fit the certificate?
usage: check_result.py <CHIP.TXT>        needs: pip install cryptography
The certificate names this one chip (serial number). Keep CHIP.TXT private."""
import sys, warnings
from cryptography.hazmat.primitives.serialization import pkcs7
from cryptography import x509
warnings.filterwarnings("ignore")
t = dict(l.split(": ", 1) for l in open(sys.argv[1], encoding="ascii").read().splitlines() if ": " in l)
print("result:", t["result"], "| generation:", t["generation"], "| protocol:", t["protocol"], "| signing:", t["signing ms"], "ms")
raw, sig, ask = (bytes.fromhex(t.get(k, "").strip()) for k in ("certificate", "signature", "challenge"))
if not raw or not sig: sys.exit("no certificate or no signature in the file")
try: certs = pkcs7.load_der_pkcs7_certificates(raw)
except ValueError: certs = [x509.load_der_x509_certificate(raw)]
c = certs[0]; k = c.public_key().public_numbers()
print("issued by:", c.issuer.rfc4514_string()); print("valid:", c.not_valid_before_utc.date(), "to", c.not_valid_after_utc.date(), "| RSA", k.n.bit_length(), "bits")
plain = pow(int.from_bytes(sig, "big"), k.e, k.n).to_bytes((k.n.bit_length() + 7) // 8, "big")
print("SIGNATURE FITS: the chip can prove itself with this certificate" if plain.endswith(ask) and plain[:2] == b"\0\1" else "### the signature does NOT fit: " + plain.hex())
