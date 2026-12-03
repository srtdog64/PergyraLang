# Fixed DRV-2 inout reader regression

Local source revision `1634ebdbd06f2e99e85717f83fcf1af827532987`.
The installed release driver SHA-256 was
`4aa45b295b8ebfcdf2f01c5af10b09db7f92aaa1daf9e95b2b8011f0a8a3f5f8`.
Both targets processed the 363,248,436-byte fixed input, SHA-256
`ab7d3d61e1493616590a98420a181e35cd20f61bf50d04ef9d7a3ce677c4d991`,
under the normal 14 GiB address-space and 1,800-second limits.

| Target | Wall seconds | Peak RSS (KiB) | Outcome |
| --- | ---: | ---: | --- |
| C | 333.80 | 2,764,324 | Collection transition refusal at 620 |
| LLVM | 322.54 | 2,765,424 | Collection transition refusal at 620 |

Both exited with status 1 and emitted no artifact. The routine is
`ParseFunctionObserved`. Its writer appends owned elements to a value-result
formal and reads the array through length, element comparisons and a direct
observer call. The first writeback proof rejected all expression uses of the
formal. A reduced call with the same read-before-append pattern reproduced
the collection-transition refusal on both targets. The revision stayed local.
