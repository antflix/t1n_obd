# SD-free session CSV restoration: offline core

Restores the original bounded CSV serializer, immutable snapshot mailbox and short-write transfer state machine. Captures elapsed milliseconds alongside the existing retained native chart values so export uses the real retained timestamps even after thinning, rather than recreating evenly spaced rows. Uses existing display units, preserves legitimate zero and blank gaps, and requires no SD card.

The native fixture exercised elapsed-time wrap, thinning, disconnected chart visibility and new-session reset. The serializer/transfer fixture covered expiry, ownership, malformed bounds, 96 rows, and partial or stalled clients. No live HTTP route or export control enabled by this checkpoint. The original bridge, local page and HTTP tests recovered separately from source history still need porting and host verification through the actual route, plus an exact connection-generation check before an export can be published.
