# Fixed DRV-2 explicit owned String push replay

Source revision `588f13191b8b6dfb83e673587fa4d592df7f46d8`.
The installed release driver had SHA-256
`6feb078280f80f285e60e89e4b0dbeb5945d2a5345eeb096944ab8ba68ea19ec`.
It was built from the receipt-bound C artifact with SHA-256
`8d626220858d2dc7b829e1db007269aab19e15311b2425caca735178b4b94545`.

The component contract, installed driver CLI, and collection replacement
gates passed. The latter exercised both backends with ASan and LSan. The
explicit push copies the element and leaves the named source String with its
original release obligation. The focused program printed `header: ownership
check done` on both backends without the 21-byte leak seen before that
obligation was retained.

Both backends then checked the 363,248,436-byte fixed input with SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
using the existing 14 GiB address-space cap and 1,800 seconds per target.

| Target | Wall seconds | Peak RSS (KiB) | First refusal |
| --- | ---: | ---: | --- |
| C | 948.27 | 6,803,300 | 3817, collection ownership transition |
| LLVM | 940.80 | 6,804,700 | 3817, collection ownership transition |

Both runs passed `CodegenPrefixOwnedStatementLine` at 3816 and returned
status 1 before publishing an artifact. They ran concurrently. The next
routine, `CodegenTypeEnvStateOwned`, builds a record from a clone and
borrows one of the clone's String elements through a sibling field.
