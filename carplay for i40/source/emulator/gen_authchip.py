"""Makes authchip_data.h: a made-up certificate and the signature of the chip check's 20 bytes.  needs: pip install cryptography
The key exists only while this runs. It has nothing to do with Apple's keys, and no iPhone accepts it."""
import datetime as dt
from pathlib import Path
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization as se
from cryptography.hazmat.primitives.asymmetric import rsa, padding, utils
from cryptography.hazmat.primitives.serialization import pkcs7
ask = b"i40 Apple chip check"; assert len(ask) == 20
k = rsa.generate_private_key(public_exponent=65537, key_size=1024); n = x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, "Emulated chip, not Apple")])
c = x509.CertificateBuilder().subject_name(n).issuer_name(n).public_key(k.public_key()).serial_number(1).not_valid_before(dt.datetime(2026, 1, 1)).not_valid_after(dt.datetime(2036, 1, 1)).sign(k, hashes.SHA256())
p7 = pkcs7.serialize_certificates([c], se.Encoding.DER); sig = k.sign(ask, padding.PKCS1v15(), utils.Prehashed(hashes.SHA1()))
arr = lambda name, b: f"static const u8 {name}[{len(b)}] = {{{','.join(map(str, b))}}};\n"
(Path(__file__).resolve().parent / "authchip_data.h").write_text("/* made by gen_authchip.py */\n" + arr("ac_text", ask) + arr("ac_cert", p7) + arr("ac_sig", sig))
print("certificate", len(p7), "bytes, signature", len(sig))
