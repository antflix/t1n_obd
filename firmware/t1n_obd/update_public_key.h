#pragma once
// Public half of the online-update signing key (ECDSA P-256). The private half
// stays on the build machine in ~/.config/t1n-update/signing_key.pem and is
// never committed. A scanner installs only manifests signed by that key.
static const char T1N_UPDATE_PUBLIC_KEY[]=
  "-----BEGIN PUBLIC KEY-----\n"
  "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEFrSHzWfS3AoM7yACmY7foXbX96tI\n"
  "de/DXgbNd45HWzWN5VfQgdY9Evk3yFi0HU5HIJ+zPvqnD/bh4mhqVoIMUQ==\n"
  "-----END PUBLIC KEY-----\n";
