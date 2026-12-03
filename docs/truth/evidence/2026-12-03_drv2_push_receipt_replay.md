# Fixed DRV-2 replay after restoring push receipts

Source revision `ae5d643f04cfb9072683d2f9ea081e1aca4db6af`.
The installed release driver SHA-256 was
`570c7c312cc68861b616d985c755d60a80e89dadd087be2e160d4d971de17891`.
The driver used the [receipt-bound C source](2026-12-03_owned_push_receipt_regression.md)
already exercised in the focused checks.

Both backends checked the same 363,248,436-byte fixed input with SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`.
Each ran with the existing 14 GiB address-space limit and 1,800-second cap.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 890.90 | 6,803,700 | 3817, collection ownership transition |
| LLVM | 895.78 | 6,803,860 | 3817, collection ownership transition |

Both passed the explicit push routine at 3816 after the receipt correction.
They returned status 1 before writing a canonical artifact. The concurrent
wall times record this replay only.
