#!/usr/bin/env python3
"""Match final.def and final.v against one completed referee response."""
import argparse
import hashlib
import json
from pathlib import Path


def require_signoff(data, hashes):
    """Cross-check the release against the full referee response."""
    if data.get('qualified') is not True or type(data.get('reward')) is not int or data.get('reward') != 1:
        raise ValueError('Matching files did not earn a qualified reward of 1')
    report = data.get('pareto_report') or {}
    recorded = report.get('artifacts_sha256') or {}
    if any(recorded.get(k) != v for k, v in hashes.items()):
        raise ValueError('Pareto report refers to different or missing artifacts')
    required = {
        'def_sha256_bound', 'netlist_sha256_bound', 'qualified',
        'infrastructure_passed', 'logic_proven', 'netlist_proven', 'drc_zero',
        'setup_beats_reference', 'hold_beats_reference',
        'power_beats_reference', 'area_beats_reference',
        'wirelength_beats_reference',
    }
    checks = report.get('checks') or {}
    failed = sorted(k for k in required.union(checks) if checks.get(k) is not True)
    if failed or report.get('all_passed') is not True:
        raise ValueError('Failed or missing referee checks ' + ', '.join(failed or ['all_passed']))
    realized = data.get('logic') or {}
    submitted = data.get('submitted_netlist') or {}
    if any(proof.get('status') != 'proven' for proof in (realized, submitted)):
        raise ValueError('Missing formal proof')
    for key in ('state_instances', 'observations'):
        if realized.get(key) is None or realized[key] != submitted.get(key):
            raise ValueError('Inconsistent formal proof coverage for ' + key)
    metrics = data.get('external_signoff') or {}
    if data.get('double_cec_passed') is not True:
        raise ValueError('Signoff requires double_cec_passed=True')
    if 'reward' in metrics and (type(metrics['reward']) is not int or metrics['reward'] != 1):
        raise ValueError('Contradictory nested reward in external_signoff')
    if 'drc' in data and (type(data['drc']) is not int or data['drc'] != 0):
        raise ValueError('Contradictory top-level drc count')
    if type(metrics.get('drc')) is not int or metrics.get('drc') != 0 or metrics.get('connectivity_passed') is not True:
        raise ValueError('Signoff requires zero DRC violations and clean connectivity')


def _require_zero_counter(data, metrics, key):
    vals = [obj[key] for obj in (data, metrics) if key in obj]
    if not vals or any(type(v) is not int or v != 0 for v in vals):
        raise ValueError(f'Electrical DRV closure requires exact integer 0 for {key} across all fields (got {vals})')


def verify(folder, feedback, require_win=False, require_drv_clean=False):
    data = json.loads(feedback.read_text())
    if data.get('stage') != 'done':
        raise ValueError('Referee response is incomplete')
    errors = []
    hashes = {}
    for ext in ['def', 'v']:
        path = folder / ('final.' + ext)
        h = hashlib.sha256()
        with path.open('rb') as f:
            for chunk in iter(lambda: f.read(1 << 20), b''):
                h.update(chunk)
        digest = h.hexdigest()
        hashes[path.name] = digest
        print(path, digest)
        if data['candidate_' + ext + '_sha256'] != digest:
            errors.append(path.name)
    if errors:
        raise ValueError('Mismatched files ' + ', '.join(errors))
    if require_win:
        require_signoff(data, hashes)
    if require_drv_clean:
        m = data.get('external_signoff') or {}
        for key in ('max_cap_viols', 'max_tran_viols'):
            _require_zero_counter(data, m, key)
    print('Both hashes match token', data['token'], 'qualified', data['qualified'],
          'reward', data.get('reward'))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('feedback', type=Path)
    parser.add_argument('--require-win', action='store_true',
                        help='Require matching proofs, clean signoff and a complete winning report')
    parser.add_argument('--require-drv-clean', action='store_true',
                        help='Additionally require 0 max_cap and 0 max_tran electrical DRV violations')
    args = parser.parse_args()
    verify(args.out, args.feedback, args.require_win, args.require_drv_clean)
