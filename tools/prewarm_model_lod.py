"""Read installed 2.5D model headers before launching D2RLoader.

Usage: py -3 tools/prewarm_model_lod.py MOD_DATA
MOD_DATA is the data directory under the installed folder-style mod MPQ.
The loader still opens and validates each model during startup.
"""

import argparse
import os
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


HEADER_SIZE = 48
WORKERS = 16
MODEL_FOLDER = Path("hd/env/model/pd2r25d")


def read_headers(paths):
    header = bytearray(HEADER_SIZE)
    for path in paths:
        with open(path, "rb", buffering=0) as model:
            if model.readinto(header) != HEADER_SIZE:
                raise OSError(f"short model header: {path}")
    return len(paths)


def prewarm(data: Path) -> int:
    models = data / MODEL_FOLDER
    paths = [
        os.path.join(folder, name)
        for folder, _, names in os.walk(models)
        for name in names
        if name.lower().endswith(".model")
    ]
    if not paths:
        raise OSError(f"no 2.5D models found in {models}")
    workers = min(len(paths), WORKERS)
    with ThreadPoolExecutor(max_workers=workers) as pool:
        return sum(pool.map(read_headers, (paths[n::workers] for n in range(workers))))


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mod_data", type=Path, metavar="MOD_DATA")
    args = parser.parse_args(argv)
    start = time.perf_counter()
    try:
        count = prewarm(args.mod_data)
    except OSError as error:
        parser.exit(1, f"{error}\n")
    print(f"Read {count:,} model headers in {time.perf_counter() - start:.2f} s.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
