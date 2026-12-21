"""Build and solve in one private job, sharing the parsed design."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import sys
import time

from design import Design
from emit import profile
from flow import large_design, solve


def compile_engine(name):
    source = Path(__file__).resolve().parent / (name + '.cpp')
    subprocess.run(['g++', '-std=c++17', '-O3', '-march=native', '-DNDEBUG',
                    '-pthread', source, '-o', name], check=True)


def prepare_tools():
    # Use only the spare build slot. The regular post-route path retries
    # on demand and can fall back to the independent Python extractor.
    from post import build_tool
    for name in ('screen', 'extractor'):
        if name == 'extractor' and not int(os.getenv('FAST_RC', '1')):
            continue
        try:
            build_tool(name)
        except subprocess.SubprocessError as error:
            print('Deferring build of', name, error, file=sys.stderr)


def main(data, seconds):
    deadline = time.monotonic() + seconds
    with ThreadPoolExecutor(max_workers=3) as pool:
        jobs = [pool.submit(compile_engine, 'router')]
        if not os.getenv('RESUME_ROUTE'):
            jobs.append(pool.submit(compile_engine, 'place'))
        db = Design(data)
        if large_design(db) and os.getenv('EARLY_BUILD', '1') == '1':
            jobs.append(pool.submit(prepare_tools))
        db.logic(Path('.'))
        Path('profile').write_text(f'{profile(db)}\n')
        for job in jobs:
            job.result()
    print(f'Prepared solver in {seconds-deadline+time.monotonic():.2f} s', file=sys.stderr)
    solve(data, deadline - time.monotonic(), db)


if __name__ == '__main__':
    main(sys.argv[1], int(sys.argv[2]))
