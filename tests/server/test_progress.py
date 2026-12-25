#!/usr/bin/env python3
"""Check GET /v1/tasks/progress in the contract and, with --server, over real HTTP.

python tests/server/test_progress.py --server build/debug/bin/audiocpp_server
Standard library only, no model weights. tests/unittests/test_server_progress.cpp covers the values during a task.
"""
import argparse
import json
from pathlib import Path
import tempfile
import unittest

from server_test_utils import Server

ROOT = Path(__file__).resolve().parents[2]
SERVER = None


class ProgressTests(unittest.TestCase):
    def test_contract_describes_the_route(self):
        contract = json.loads((ROOT / 'app/server/server_contract.json').read_text(encoding='utf-8'))
        route = contract['paths']['/v1/tasks/progress']
        self.assertEqual(list(route), ['get'])
        schema = route['get']['responses']['200']['content']['application/json']['schema']
        self.assertEqual(schema, {'$ref': '#/components/schemas/TaskProgress'})
        progress = contract['components']['schemas']['TaskProgress']
        self.assertEqual(set(progress['properties']), {'stage', 'done', 'total'})
        self.assertEqual(progress['required'], ['stage'])

    def test_idle_server_and_failed_task(self):
        if SERVER is None:
            self.skipTest('pass --server to run real HTTP checks')
        for parallel in (False, True):
            with self.subTest(parallel=parallel), tempfile.TemporaryDirectory() as folder:
                model = {'id': 'song', 'family': 'ace_music', 'task': 'gen', 'mode': 'offline',
                         'path': str(Path(folder) / 'no-model.gguf'), 'lazy': True,
                         'model_spec_override': str(ROOT / 'model_specs/ace_music.json')}
                with Server(SERVER, [model], 'cpu', 0, Path(folder) / 'server', parallel_jobs=parallel) as server:
                    self.assertEqual(server.api('/v1/tasks/progress'), (200, {'stage': ''}))
                    status, _ = server.api('/v1/tasks/run', {'model': 'song', 'request': {'text': 'folk'}})
                    self.assertEqual(status, 500)
                    self.assertEqual(server.api('/v1/tasks/progress'), (200, {'stage': ''}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path)
    args, rest = parser.parse_known_args()
    SERVER = args.server.resolve() if args.server else None
    unittest.main(argv=[__file__, *rest])
