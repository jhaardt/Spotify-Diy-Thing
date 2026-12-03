import argparse
import ipaddress
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path


DEFAULT_IP = "192.168.5.177"


def find_openssl(explicit_path):
    if explicit_path:
        return explicit_path

    openssl = shutil.which("openssl")
    if openssl:
        return openssl

    if os.name == "nt":
        git_openssl = Path(r"C:\Program Files\Git\usr\bin\openssl.exe")
        if git_openssl.is_file():
            return str(git_openssl)

    raise SystemExit("OpenSSL was not found; pass its path with --openssl.")


def main():
    parser = argparse.ArgumentParser(
        description="Generate a local self-signed HTTPS certificate for the ESP32 callback."
    )
    parser.add_argument("ip", nargs="?", default=DEFAULT_IP)
    parser.add_argument("--openssl", help="Path to the OpenSSL executable.")
    args = parser.parse_args()

    try:
        ip_address = ipaddress.IPv4Address(args.ip)
    except ipaddress.AddressValueError as error:
        parser.error(str(error))

    openssl = find_openssl(args.openssl)
    project_dir = Path(__file__).resolve().parents[1]
    output = project_dir / "SpotifyDiyThing" / "tlsCredentials.h"

    with tempfile.TemporaryDirectory() as temporary_directory:
        key_path = Path(temporary_directory) / "server.key"
        cert_path = Path(temporary_directory) / "server.crt"
        subprocess.run(
            [
                openssl,
                "req",
                "-x509",
                "-newkey",
                "rsa:2048",
                "-nodes",
                "-sha256",
                "-days",
                "365",
                "-keyout",
                str(key_path),
                "-out",
                str(cert_path),
                "-subj",
                "/CN=%s" % ip_address,
                "-addext",
                "subjectAltName=IP:%s" % ip_address,
                "-addext",
                "basicConstraints=critical,CA:FALSE",
                "-addext",
                "keyUsage=critical,digitalSignature,keyEncipherment",
                "-addext",
                "extendedKeyUsage=serverAuth",
            ],
            check=True,
        )

        certificate = cert_path.read_text(encoding="ascii")
        private_key = key_path.read_text(encoding="ascii")

    header = (
        "#pragma once\n\n"
        "static const char tlsServerCert[] = %s;\n"
        "static const char tlsServerKey[] = %s;\n"
        % (json.dumps(certificate), json.dumps(private_key))
    )
    output.write_text(header, encoding="ascii")
    print("Generated local HTTPS credentials for %s: %s" % (ip_address, output))


if __name__ == "__main__":
    main()
