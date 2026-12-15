#!/usr/bin/env python3
"""Upload files to the scanner's storage over Wi-Fi and verify each by readback."""
import hashlib
import urllib.error
import urllib.parse
import urllib.request
import uuid

def request(base, path, data=None, headers=None, timeout=25):
    url = base.rstrip("/") + path
    method = "POST" if data is not None else "GET"
    req = urllib.request.Request(url, data=data, method=method, headers=headers or {})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as res:
            return res.read()
    except urllib.error.HTTPError as exc:
        raise RuntimeError(f"{path}: HTTP {exc.code}: {exc.read()[:250]!r}") from exc


def upload(base, filename, data):
    boundary = "t1n" + uuid.uuid4().hex
    body = (
        ("--" + boundary + "\r\n"
         + 'Content-Disposition: form-data; name="asset"; filename="' + filename + '"\r\n'
         + "Content-Type: application/octet-stream\r\n\r\n").encode()
        + data + ("\r\n--" + boundary + "--\r\n").encode()
    )
    urlpath = "/api/sd/upload?name=" + urllib.parse.quote(filename)
    result = request(base, urlpath, body,
                     {"Content-Type": "multipart/form-data; boundary=" + boundary},
                     timeout=50)
    print("Upload:", result.decode("utf-8", "replace"))
    actual = request(base, "/api/sd/file?name=" + urllib.parse.quote(filename))
    if hashlib.sha256(actual).digest() != hashlib.sha256(data).digest():
        raise RuntimeError(filename + ": SD readback SHA256 mismatch")
    print("Verified:", filename, len(data), "bytes")
