"""Small behavioral controls for the ownership stress judge, run before the suite."""
from __future__ import annotations

import contextlib
import io
import tempfile
import unittest
from pathlib import Path

import ownership_cleanup_stress_observe as observe
import ownership_cleanup_stress_verdict as verdict


class StressControls(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)

    def run_sample(self, second: str, kind: str = "program", first: str = "echo ok"):
        route = "general-c"
        (self.root / "native.rc").write_text("0\n")
        (self.root / "expected").write_text("ok\n")
        exe = self.root / f"{route}.exe"
        exe.write_text('#!/bin/sh\ncase "$ASAN_OPTIONS" in\n'
                       f'  *detect_leaks=1*) {second} ;;\n  *) {first} ;;\nesac\n')
        exe.chmod(0o700)
        return observe.judge(self.root, route, kind)

    def test_measurement_must_complete(self):
        self.assertEqual(self.run_sample("exit 0"), ("CLEAN", 0, 0))
        self.assertEqual(self.run_sample("exit 124")[0], "TIMEOUT")
        self.assertEqual(self.run_sample("exit 1")[0], "SAN_FAIL")
        self.assertEqual(self.run_sample("echo 'runtime error: stopped' >&2")[0], "MEMERR")
        self.assertEqual(self.run_sample("exit 0", first="echo wrong")[0], "WRONG")
        self.assertEqual(self.run_sample("exit 0", "refuse", "exit 1")[0], "CRASH")
        self.assertEqual(self.run_sample("exit 124", "refuse")[0], "TIMEOUT")
        self.assertEqual(self.run_sample("exit 0", "refuse")[0], "ADMITTED_CLEAN")

    def test_leak_report_and_status_must_agree(self):
        header = "echo '==1==ERROR: LeakSanitizer: detected memory leaks' >&2"
        summary = "echo 'SUMMARY: AddressSanitizer: 17 byte(s) leaked in 2 allocation(s).' >&2"
        report = f"{header}; {summary}"
        leak = f"{report}; exit {observe.LEAK_EXIT}"
        self.assertEqual(self.run_sample(leak), ("LEAK", 17, 2))
        self.assertEqual(self.run_sample(leak, "refuse"), ("ADMITTED_LEAK", 17, 2))
        for incomplete in (report, f"exit {observe.LEAK_EXIT}", f"{header}; exit {observe.LEAK_EXIT}",
                           f"{summary}; exit {observe.LEAK_EXIT}", f"{report}; {leak}"):
            with self.subTest(incomplete=incomplete):
                self.assertEqual(self.run_sample(incomplete)[0], "SAN_FAIL")

    def test_refusal_needs_the_borrow_diagnostic(self):
        log = self.root / "diagnostic"
        log.write_text("Diagnostic: pgy.selfhost.semantic.v1\nStatus: error\nStage: semantic\n"
                       "Code: borrow_boundary_escape\n- boundary: unrelated\n")
        self.assertEqual(observe.refusal(log, "refuse"), "EMIT_FAIL")
        log.write_text("CODEGEN ERROR: stage=collection_range node=-1 source=AST_FOR_LOOP\n")
        self.assertEqual(observe.refusal(log, "refuse"), "CODEGEN_BLOCKED")
        log.write_text('[{"severity":"error","stage":"semantic","code":"PGY_SEM_BORROW_ESCAPE"}]')
        self.assertEqual(observe.refusal(log, "native"), "REFUSED_OK")
        log.write_text('[{"severity":"error","stage":"parse","code":"PGY_PARSE_SYNTAX"}]')
        self.assertEqual(observe.refusal(log, "native"), "ORACLE_INVALID")
        log.write_text("")
        self.assertEqual(observe.refusal(log, "native"), "ORACLE_INVALID")
        self.assertEqual(observe.refusal(log, "refuse"), "EMIT_FAIL")
        self.assertEqual(verdict.compare(("REFUSED_OK", 0, 0), ("ADMITTED_CLEAN", 0, 0)), "worse")
        self.assertEqual(verdict.compare(("CODEGEN_BLOCKED", 0, 0), ("REFUSED_OK", 0, 0)), "better")

    def test_one_complete_diagnostic_for_this_source(self):
        log = self.root / "mir.log"
        valid = ("Diagnostic: pgy.selfhost.semantic.v1\nStatus: error\nStage: semantic\n"
                 "Severity: error\nCode: borrow_boundary_escape\nReason: retained loan\n"
                 f"Fix: read earlier\nSpan: {self.root.name}.pgy:8:5\nFacts:\n"
                 "- boundary: indexed_string_use_after_element_release\n- type: String\n")
        for trailer in ("", "pgy: self-host source LLVM intent failed with code 1\n",
                        "pgy: self-host driver failed (exit 1) emitting C for input.pgy -> out.c\n"):
            log.write_text(valid + trailer)
            self.assertEqual(observe.refusal(log, "refuse"), "REFUSED_OK")
        wrong_code = valid.replace("borrow_boundary_escape", "unrelated")
        wrong_boundary = valid.replace("indexed_string_use_after_element_release", "unrelated")
        for invalid in (wrong_boundary + wrong_code, valid + valid, valid + "- boundary: unrelated\n",
                        valid.replace("Severity: error\n", ""), valid.replace("String", "Int"),
                        valid.replace(self.root.name + ".pgy", "another.pgy"),
                        valid.replace("Facts:\n", ""), valid + "Status: success\n"):
            with self.subTest(invalid=invalid):
                log.write_text(invalid)
                self.assertEqual(observe.refusal(log, "refuse"), "EMIT_FAIL")

    def test_incomplete_or_worse_run_cannot_replace_baseline(self):
        baseline, current = self.root / "baseline", self.root / "current"
        good = [f"example\t{r}\tCLEAN\t0\t0\n" for r in verdict.ROUTES]
        negative = [f"loan\t{r}\tREFUSED_OK\t0\t0\n" for r in verdict.ROUTES]
        complete = "".join(good + negative)
        baseline.write_text(complete)
        rows = {
            "no results": [],
            "missing route": good[1:] + negative,
            "missing program": good,
            "duplicate hides timeout": [good[0].replace("CLEAN", "TIMEOUT")] + good + negative,
            "unknown": [good[0].replace("CLEAN", "UNKNOWN")] + good[1:] + negative,
            "unknown route": [good[0].replace("general-c", "other")] + good[1:] + negative,
            "wrong oracle": good + ["loan\tnative\tORACLE_INVALID\t0\t0\n"],
            "inconsistent count": [good[0].replace("0\t0", "7\t1")] + good[1:] + negative,
            "lost diagnostic": good + [negative[0].replace("REFUSED_OK", "CODEGEN_BLOCKED")] + negative[1:],
            "admitted negative": good + [negative[0].replace("REFUSED_OK", "ADMITTED_CLEAN")] + negative[1:],
            "leak": [good[0].replace("CLEAN\t0\t0", "LEAK\t1\t1")] + good[1:] + negative,
            "measurement": [good[0].replace("CLEAN", "SAN_FAIL")] + good[1:] + negative,
        }
        argv = ["judge", str(current), str(baseline)]
        with contextlib.redirect_stdout(io.StringIO()):
            for name, sample in rows.items():
                current.write_text("".join(sample))
                for options in ([], ["--write-baseline"]):
                    with self.subTest(name=name, options=options):
                        try:
                            rc = verdict.main(argv + options)
                        except SystemExit as exc:
                            rc = exc.code
                        self.assertTrue(rc)
                        self.assertEqual(baseline.read_text(), complete)
            current.write_text(complete)
            self.assertEqual(verdict.main(argv), 0)
            current.write_text(complete + "".join(good).replace("example", "added"))
            self.assertEqual(verdict.main(argv + ["--write-baseline"]), 0)
            self.assertEqual(verdict.main(argv), 0)


if __name__ == "__main__":
    unittest.main()
