# Recursive `inout` writeback and copied element reads

Verified on the patch based on `29f16efaddba8855ff80bec5775809522378a4fb`.
The Pergyra-built test driver SHA-256 was
`0ece401bcb7b81506fa22dfeffd88bfe65b6e2bf51732cba76bb59c8af854f89`.
Its generated C source SHA-256 was
`e4454ef93f538c145f643903a4532c4b4d973a15b5282223eaa65402da54b3cf`.

The [focused gate](../../../tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.py)
now appends through a recursive forwarding routine and copies an array
element into a TextBuilder. C and LLVM under ASan/UBSan with leak detection
each freed all 56 allocations, 1,112 bytes, with no allocations live at exit.
Both installed targets and both native targets printed `1, 4, -1, -1, false, 1`.
The prior installed release driver refused the same fixture MIR on both
backends. The missing append receipt still prevents publication.

The effect proof visits each admitted callee formal at most once per query.
A read-only edge cannot grant writeback, and the caller's direct readers
must confine the descriptor and its element loans before deep release is
selected. The text copy is recognized by the TextBuilder append ABI identity.
The component, replacement cleanup and keyword inventory gates passed.
