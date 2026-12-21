# Online updates and saved Wi-Fi networks

From 1.10.83 (r16) the scanner updates itself over any Wi-Fi network that has
internet, so a unit handed to someone else keeps getting fixes without a
computer.

## What the scanner does

- **Wi-Fi.** No network or password is built into the firmware. Networks are
  added from the touchscreen (More → Wi-Fi network) or the web app (System →
  Wi-Fi). The scanner remembers up to 8 and joins the strongest saved one in
  range. A phone hotspot works. Its own access point (`T1N-Scanner`,
  192.168.4.1) is always on for first setup.
- **Checking.** It fetches `update.txt` from
  `https://github.com/antflix/t1n_obd/releases/latest/download/update.txt`
  15 seconds after it first gets online, when the van wakes up (the engine
  answers again after being off for 10 minutes), and once a day. A failed check
  is retried every 15 minutes while it is online.
- **Asking.** If the published version is newer, the screen opens *Software
  update* with the release notes and **Update now** / **Later**. It never opens
  while the van is moving or over another screen. Later hides it until the next
  wake-up. The More → Software update button and the web app (System →
  Firmware) show the same offer.
- **Installing.** Only when asked, with the van stopped and no guided test
  running. The scanner pauses diagnostics, downloads the image to the spare
  app slot, and checks it against the signed manifest before it restarts.
- **Rollback.** A new version is kept only once the screen is up and the main
  loop has run for a minute. If it crashes or resets before then, or the screen
  is not up within four minutes, the bootloader starts the previous version
  again. The scanner then says so and never offers that version again.

## Security

`update.txt` is signed with an ECDSA P-256 key. The scanner checks the
signature against the public key built into its firmware
(`firmware/t1n_obd/update_public_key.h`), and checks the image's SHA-256 and
size against the signed manifest. A changed manifest or image is refused, as
is one signed with any other key.

The private key is `~/.config/t1n-update/signing_key.pem` on the Home Assistant
machine. It is not in Git. **Keep a backup copy somewhere safe.** Without it,
no scanner will ever accept another online update; they would all need a
USB reflash to get a new key.

Manual uploads (web app → Firmware → Install from a file, or `/update`) are not
signature-checked. Anyone on the scanner's Wi-Fi can use them.

## Publishing a version

1. Bump `FIRMWARE_VERSION` in `firmware/t1n_obd/t1n_obd.ino`.
2. Rewrite `firmware/RELEASE_NOTES.txt`. Its first line is the exact version,
   then up to 6 lines of `- ` in plain ASCII, 120 characters at most. These
   lines are what the driver sees.
3. Commit, push and run `scripts/end_turn_release.py` as usual.
4. Run `scripts/publish_update.py`, which signs the release image and writes it
   to `.workbench/update-publish/<version>/`. Then run
   `scripts/publish_update.py --upload`, which creates the GitHub release
   `v<version>` and attaches the image and `update.txt` while the release is
   still a draft. Only then does it publish the release as the latest.

`--upload` needs a fine-grained GitHub token in
`~/.config/t1n-update/github_token` (mode 600). Give it access to this
repository only, with *Contents: read and write*.

## Testing without publishing

`POST /api/update/check` with `url=http://<computer>:<port>/update.txt` points
the scanner at a test manifest until it restarts. The signature is still
required. `GET /api/update/status` shows:

- the state and the offered version with its notes;
- `otaState`, which reads `pending-verify` for a new build that has not proven
  itself yet;
- whether a rollback happened.
