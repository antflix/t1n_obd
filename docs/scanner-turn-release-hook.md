# Scanner turn checkpoint

This hook is scoped to the dedicated scanner repository at /home/ant/t1n_obd on Home Assistant. Before
ending a working turn, stage only reviewed source changes. Never stage other
people's edits, credentials, raw diagnostic files, or generated binaries.
Codex loads the repository Stop hook after its normal trust review. Dot chats
without a native Stop event invoke the same script at the end of working turns.

The worker commits staged source, verifies the GitHub ref (or queues the
commit for the existing authenticated ML4 relay), and builds from the exact
commit into durable home storage. It never force-pushes. The tool-only branch
does not build firmware. The publisher only accepts an exact queued branch
tip, and cannot deploy. Scheduled work runs the checkpoint without upload.

Fresh builds and cached bundles are checked offline: the ZIP manifest has
to match the packaged files, and the Tests assets served from flash have to
match the bytes embedded in the firmware. This checks packaging, not device
behavior or release approval.

Direct release jobs set --allow-upload only after independently qualifying
the build. The worker requires approved.json in the commit's release directory
with commit, version, from, profile, app and web hashes. Bundle hashes,
expected device firmware and native display status are checked before sending.
An unreachable device leaves GitHub and the builds untouched. A possibly
successful OTA is not automatically resent; on the next qualified run,
verification resumes against the version actually running on the device.
