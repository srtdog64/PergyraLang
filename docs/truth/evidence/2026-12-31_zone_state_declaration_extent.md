# Zone state declaration extent is owned by parsed names

Checked December 31, 2026 KST. Source commit `218445682f637c4858d6c25996403208c0e3fd77`, tree `87e8bb6c22cbc312eb5ed7eb4224ee484844e500`, base `98113c7f457c15e4a8b2e7d29dc981c1bc75da25`.

The self-host source zone state parser already reads each required name and delimiter, then discarded that extent and read until a line ending. That could swallow another declaration or malformed suffix, hiding the existing refusal. The parser now renders only its already checked names and resumes from the checked cursor, allowing the existing member grammar to decide what follows. No new state kind, role or permission policy, runtime admission, or IR change.

- Independent source review GO for the declaration boundary only, exact patch SHA-256 `d60ed2084e4011b09762629edfabe3458acfeb6b12452fbe2db7f5db5ada9ac3`; staged tree independently reproduced. Production counted size 493 to 488 lines.
- Root actually replayed all 49 inputs on the existing native, before and after focused C tool legs (147 runs); every input, executable and stdout/stderr hash and exit status matched archived records. Expected outcomes 23/49 to 49/49: 22 native-byte-equal valid, 19 unchanged required unsupported maintain refusals after correction, and eight expected malformed-token refusals. Eleven focused parity cases registered in both selected backend loops; extracted C test before failed, after passed.
- Source parser previously swallowed unsupported/malformed trailing tokens; correction preserves refusal of that unsupported grammar instead of adding semantic authority. The missing typed maintained-state representation remains a separate HOLD.
- Full current parser parity on both backends, current installed-driver execution, 1,025-program resweep, LSan, registry SoT row and remote CI remain unverified. Exact raw probe in local `pgy-state-extent-981-j9z74e1z` artifact receipt.
