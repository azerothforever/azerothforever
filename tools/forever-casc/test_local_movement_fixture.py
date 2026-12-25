import unittest

from verify_local_movement_fixture import fixture_payload


class MovementFixtureTest(unittest.TestCase):
    def test_payload_and_binding(self):
        identity = (1, 39, 33, 782779, 786440)
        a, b = (-600., -4000., 10.), (-596., -3997., 10.)
        point = {"fixture": [1, *a, 0., *identity[1:], 10., 9, 0, 10., 9, 0, 0, 1, *a, 0., 1]}
        terrain = dict(height=10., area=9, hole=False)
        evidence = dict(status="ready_for_state_fixture", start=a, end=b, orientation=0.,
                        static_clear=True, ground_ray="terrain_above", source=[terrain, terrain],
                        native=[terrain, terrain], path=dict(status="complete", start_projection=a,
                        end_projection=b, start_distance=0., end_distance=0., path_polygons=1,
                        path_points=2, length=5.))
        fixture, payload = fixture_payload(point, identity, evidence)
        self.assertEqual(fixture, point["fixture"])
        self.assertEqual(len(payload.split()), 32)
        self.assertEqual(payload.split()[-6:], ["1", "1", "1", "1", "2", "5.0"])
        wrong = dict(evidence, orientation=.5)
        with self.assertRaises(ValueError):
            fixture_payload(point, identity, wrong)
        with self.assertRaises(ValueError):
            fixture_payload(point, identity, dict(evidence, static_clear=False))
        with self.assertRaises(ValueError):
            fixture_payload(point, identity, dict(evidence, status="unavailable"))
