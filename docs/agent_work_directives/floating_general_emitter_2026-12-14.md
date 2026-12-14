# Float and Double values on the general MIR emitter (2026-12-14)

Status: ACTIVE. Base revision `0576ad4db`. One agent, branch `float-ge`.
Outputs are implementation candidates; the integration gate below decides.

## Objective card

- Objective: the general MIR emitter (scalar program route, C and LLVM)
  admits `Float` and `Double` values with output equal to the native
  compiler: arithmetic, negation, comparison, `Log`, `ToString`,
  conversions and the math builtins, then Float elements.
- Measured start (sweep `lit3` on `4717da2c0`): 66 programs mention `Float`,
  `Double` or a decimal literal; native admits 53. Default C: 36 equal,
  17 refused. General LLVM: 11 equal, 42 refused. The first refusal is
  `expression-kind` at a Float operator or `builtin-call` at a Float
  builtin.
- Priority: semantic identity (the MIR ABI row fixes the width: `Float` is
  f32 and `Double` f64 on both native backends), one operator family per
  ABI row, fail-closed refusal for every shape a slice does not emit,
  behavioural negative gate, then patch size.
- Fact owners: MIR `abi-type` rows and graph node kinds; the ABI layout
  rows give the C value type; `direct_mir_scalar_program_floating_runtime_owner.pgy`
  gives the `%g` text native's `pgy_float_to_string`/`pgy_double_to_string`
  print; the runtime call ABI rows name the checked Float conversions and
  the f32 runtime functions (`CompilerRuntimeCallAbiFloatMathSourceAt`).
- Last consumers: the scalar program C and LLVM expression emitters, the
  scalar-CFG local and Log emitters.
- Forbidden: a per-program route, a type table beside the ABI rows,
  computing Float arithmetic in double on one backend, falling back to the
  round trip once the scalar route claims a program.

## Found before the change

The route already admits Float literals, locals, formals, results and
`Log`. The LLVM emitter stores Float as `double` while both native
backends use f32 and the general C emitter uses `float`. The general C
emitter writes a Float literal as its bare decimal text, a C `double`, where
native C writes `((float)<value>)`. Neither shows in output today because no
Float operator is admitted; both would once one is.

## Slices

- 6a, operators: `+ - * /`, unary `-` and the six comparisons on two
  operands of one floating row. One kind per operator for both rows; the
  node's ABI row picks `float` or `double`. LLVM uses `fadd`/`fsub`/
  `fmul`/`fdiv`/`fneg` and the predicates native LLVM uses (`oeq`, `one`,
  `olt`, `ole`, `ogt`, `oge`); C writes the operators. Float becomes f32 on
  LLVM: storage, formals, results, a literal as `fptrunc double <text> to
  float`, and `fpext` before the variadic print. C writes a Float literal as
  `((float)<text>)`. Refused by name: mixed `Float`/`Int` or `Float`/`Double`
  operands, `%` on floats.
- 6b, text: `ToString` of Float and Double as a fresh String, one runtime
  ABI row each (generated helper, `%g` of the value widened to double).
- 6c, Double and conversions: Double locals, formals, results and `Log`;
  `ToFloat`, `ToInt`, `Double(...)` and `as` casts between Int, Long, Float
  and Double with native's rounding.
- 6d, math builtins on Float: `Sqrt`, `Pow`, `Abs`, `Floor`, `Ceil`,
  `Round`, `Min`, `Max`, `Clamp`, the trigonometric functions, `Exp`,
  `MathLog`, `Log2`, `Log10`.
- 6e, elements: Float and Double in Arrays, record fields and collections.

## Slice notes

- 6a (branch `float-ge`): the Float mini-sweep moves `float_signature`,
  `float_arith_chain` and `float_compare_branches` from refused to equal on
  general LLVM (14 equal, 39 refused); default C does not move (36/17) and
  no equal program moves. The compound assignments (`+=` and the rest)
  already reach the general emitter through
  `mir_compound_arithmetic_projection_owner.pgy`, which now writes
  `f<op> float`; default C's round trip still refuses a Float compound
  assignment, so the gate runs that program on the other four legs.
- NaN is left out of the gates: native C's `!=` is true on a NaN operand,
  native LLVM's `fcmp one` is false. The general emitters follow their own
  native backend; the two natives disagree with each other.
- A Float literal reaches LLVM only with a digit before the point: the
  literal kind requires one, since `fptrunc double .5` is not LLVM syntax.
- 6b: `ToString` of Float and Double are kinds 196/197 with runtime rows
  280/281 (`pgy_float_to_string`, `pgy_double_to_string`, generated
  helpers that `snprintf` `%g`). The projected text facts are read in
  place: returning a field of a borrowed projection was refused by the
  ownership checker on the DRV-2 build.
- 6c: Double locals, formals, results, `Log`, operators and compound
  assignment; `as` casts Int/Long to Float (`(float)` / `sitofp`) and Float
  to Int/Long through the checked runtime rows 243/244, which panic on NaN
  or out of range. Native refuses `as Double`, casts from Double and mixed
  Double/Float operands, so none is admitted. Both natives round a decimal
  literal to f32 where a Double is expected; the literal's contextual type
  makes it a Double node holding that widened value. The cast node carries
  its runtime row, so its readiness runs before the generic refusal of a
  node with a runtime row. A Double compound assignment on the general C
  route printed `0.000000` (its temporaries were `long long`) until the C
  compound owner took the ABI row's `double`.
- 6d: `Sqrt`, `Pow`, `Floor`, `Ceil`, `Round`, the six trigonometric
  functions, `Exp`, `MathLog`, `Log10`, `Log2` and `ToFloat(String)` are
  one kind (201) whose runtime row (282..298, symbol = builtin name, shape
  `float_to_float`, `float_float_to_float` or `string_to_float`) names the
  function; C calls it through the runtime header, LLVM declares it. The
  row is selected at admission, not carried by the graph. `Abs`, `Min`,
  `Max` and `Clamp` of Float or Double values are kinds 202..205 that
  compare and select as native LLVM does. Native C writes `Clamp` as its
  Int runtime function, so a Float Clamp with a fraction truncates on
  native C only (a native C defect, not fixed here); the gate keeps Clamp
  results whole. The self-host front end typed `Min`/`Max` of Double as
  unresolved; its polymorphic result now admits Double as native does.
- 6d, after: `ToFloat` of a fresh String (`ToFloat(a + ".5")`) leaked the
  operand on both general backends. `ToFloat` is now its own kind (206)
  under the same runtime row, and it is a retiring String observer like
  `==` on Strings: C wraps the call and frees the fresh operand, LLVM frees
  it after the call. Float and Double locals carried around a loop or
  joined after a branch are phi values (memory locals on both backends).
  The front end forced Int on `Abs`/`Min`/`Max` operands even for Float; it
  now does so only when the registry type is unknown. `Clamp` arguments are
  admitted one prefix at a time like every builtin, so the Float signature
  accepts a prefix of its operands.
- 6e, records: Float and Double record fields are admitted (field facts,
  C field type from the ABI row, LLVM `float`/`double`). A decimal literal
  in a Double field or argument and a whole literal where a Long is
  expected take the context's type, through a unary minus too; the context
  of a struct literal field is the field's declared type. Native LLVM
  refuses a record whose Double field is built from a decimal literal (it
  types the literal Float there); native C and every self-host leg agree.
- 6e, still refused by name: `Array<Float>`, `Array<Double>` (no ABI layout
  row; `Array<Long>` has row 12 for indexing only), `List`/`Set`/`Queue` of
  Long or Double (the runtime has only raw exports for them) and
  `Option<Float|Double|Long>` (ABI rows exist, not admitted). Each needs an
  element row on both backends; that is its own slice.
- 6e, measured and held (2026-12-14, sweep on `fs27`): these shapes reach 5
  of the 2,746 swept programs (`array_scalar_aggregate_core`,
  `array_double_aggregate_core`, `option_int_core`,
  `collection_value_widening`, `scalar_arrays`); the rest of the 18 corpus
  files that name them stop earlier, in the self-host front end. Each
  scalar element Array is its own path today: `Array<Bool>` alone is named
  in 59 general-route owners. Copying that path per element type is the
  per-shape growth V1 removes, so the next step is one scalar-element Array
  path keyed by the ABI row (element C/LLVM type, width, literal, index,
  push, release), with Int and Bool moved onto it first and Long, Float
  and Double added as rows. Until then the shapes stay refused by name.
- Native defects found and not fixed here: native C writes a Float `Clamp`
  as its Int runtime function; default C's round trip writes `Clamp` with
  no declaration; default C drops buffered stdout at a runtime panic.

## Gates

- Mini-sweep after each slice: the 53 programs native admits, C and LLVM,
  against native output; no previously equal program may move.
- Collection-style gate `direct_mir_general_route_floating_value_owner.sh`:
  positives equal on native C, native LLVM, general C and general LLVM;
  each slice's out-of-scope shapes refused by name.
- Integration: `make ci-push-linux` all, full driver bootstrap gen2==gen3,
  full sweep and the quiet DRV-2 pair, before push.
