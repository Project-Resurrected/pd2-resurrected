"""Run hosted Python discovery and fail if a required test unexpectedly skips."""
import io
import sys
import unittest
from concurrent.futures import ProcessPoolExecutor
from multiprocessing import get_context
from pathlib import Path

# Only cases with optional local extracts or 2.5D source inputs may skip in hosted Windows CI.
MISSING_PD2 = "trusted-tier: no pd2-data: run tools/pd2_extract.py"
MISSING_MXL = "trusted-tier: set PD2R_MXL to an MXL2012-D2R checkout"
EXPECTED_SKIPS = {
    # Simulates the effect built from the stock backlight, which only an installed game holds (#3539)
    "test_cosmetics_art.AngelicWings.test_wings_follow_the_walking_direction_and_keep_it_at_rest":
        "trusted-tier: set PD2R_GAME to a D2R 3.3 or 3.4 folder (read only)",
    "test_act5_monpreset.Act5MonPreset.test_reimport_reproduces_monpreset":
        "trusted-tier: needs pd2-data and D2R's stock tables",
    "test_monprop_skill_ids.MonpropSkillIds.test_par_names_match_pd2": MISSING_PD2,
    "test_native_map_items.NativeMapItems.test_type2_matches_the_paired_pd2_map_per_tier":
        "trusted-tier: needs the PD2 data",
    "test_pd2_25d_light.MxlLightTests.test_a_stock_key_light_keeps_its_scale": MISSING_MXL,
    "test_pd2_25d_light.MxlLightTests.test_lamp_entity_matches_the_stock_point_light": MISSING_MXL,
    "test_pd2_25d_light.MxlLightTests.test_lamps_become_point_lights_once": MISSING_MXL,
    "test_pd2_25d_light.MxlLightTests.test_no_stock_key_light_takes_the_row_for_every_map_level": MISSING_MXL,
    "test_pd2_25d_light.MxlLightTests.test_pd2_level_137_ambient": MISSING_MXL,
    "test_pd2_25d_light.MxlLightTests.test_stock_rule_keeps_the_stock_light_for_the_same_ambient": MISSING_MXL,
    "test_pd2_25d_stage.DeterministicBuildTests.test_two_clean_builds_match":
        "trusted-tier: set PD2R_MXL, PD2R_S14, PD2R_D2R_EXTRACT to the local inputs",
    "test_pd2_25d_stage.FogWashTests.test_the_wash_donor_draws_its_full_alpha":
        "trusted-tier: set PD2R_MXL and PD2R_D2R_EXTRACT",
    "test_pd2_25d_stage.LodCheckTests.test_mxl_merge_keeps_the_others": MISSING_MXL,
    "test_pd2_25d_upscale.DeterministicUpscaleTests.test_two_cold_4x_builds_match_and_the_warm_cache_agrees":
        "trusted-tier: set PD2R_MXL, PD2R_S14, PD2R_D2R_EXTRACT, PD2R_ESRGAN to the local inputs",
    "test_skill_icons.ApplyTests.test_hireable_lines_match_the_hireableiconcel_cells": MISSING_PD2,
    "test_standalone_package.PackageTests.test_round_trip_and_size_limit":
        "trusted-tier: no StormLib DLL: set PD2R_STORMLIB",
    "test_teleport_blockers.TeleportBlockers.test_only_the_monastery_map_places_blockers":
        "no PD2 s14-alliance map extract (PD2R_S14)",
    "test_vendor_sell_refusals.VendorSellRefusals.test_pd2s_type_ids_are_those_codes": MISSING_PD2,
}

# Keep the two longest suites in separate processes with smaller suites that use their own fixtures.
WORKER_MODULES = (
    ("test_archangels_wake", "test_hosted_workflow"),
    ("test_install_plugins", "test_upstream_reference"),
)


def required_tests_passed(result):
    if not result.wasSuccessful() or result.testsRun <= len(result.skipped):
        return False
    for test, reason in result.skipped:
        test_id = test.id()
        if EXPECTED_SKIPS.get(test_id) != reason:
            print(f"::error::Unexpected hosted skip: {test_id}: {reason}", file=sys.stderr)
            return False
    return True


def test_cases(suite):
    for test in suite:
        if isinstance(test, unittest.TestSuite):
            yield from test_cases(test)
        else:
            yield test


def run_suite(suite, stream=None):
    return required_tests_passed(unittest.TextTestRunner(stream=stream, verbosity=2).run(suite))


def run_worker(suite):
    stream = io.StringIO()
    passed = run_suite(suite, stream)
    return passed, stream.getvalue()


def run_hosted_tests(discovered):
    main = unittest.TestSuite()
    workers = [unittest.TestSuite() for _ in WORKER_MODULES]
    worker_by_module = {module: suite for modules, suite in zip(WORKER_MODULES, workers) for module in modules}
    for test in test_cases(discovered):
        worker_by_module.get(test.id().partition(".")[0], main).addTest(test)

    workers = [suite for suite in workers if suite.countTestCases()]
    if not workers:
        return run_suite(main)

    with ProcessPoolExecutor(max_workers=len(workers), mp_context=get_context("spawn")) as pool:
        results = [pool.submit(run_worker, suite) for suite in workers]
        passed = not main.countTestCases() or run_suite(main)
        for result in results:
            worker_passed, output = result.result()
            sys.stderr.write(output)
            passed &= worker_passed
    return passed


if __name__ == "__main__":
    tests = unittest.defaultTestLoader.discover(str(Path(__file__).resolve().parent / "tests"))
    sys.exit(0 if run_hosted_tests(tests) else 1)
