# Copyright 2026 MRider team contributors
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

import math

import numpy as np
import pytest

from mitt_localization.scan_matching import KeyframeOdometry


def rotation(yaw):
    return np.array([[math.cos(yaw), -math.sin(yaw)],
                     [math.sin(yaw), math.cos(yaw)]])


def world_to_local(points, pose):
    return (points - pose[:2]) @ rotation(pose[2])


def room_returns():
    # Two walls and a diagonal surface constrain both translation and yaw.
    walls = [
        ((-2.4, 1.7), (2.1, 1.7)),
        ((2.1, 1.7), (2.1, -2.0)),
        ((-2.4, -1.4), (-0.2, -2.1)),
    ]
    return np.concatenate([np.linspace(start, end, 100) for start, end in walls])


def test_pose_is_vehicle_motion_with_an_offset_rotated_lidar():
    world_points = room_returns()
    # Approximate vehicle 1's forward offset, with a nonzero test mount yaw.
    mount = np.array([0.24, 0.0, 0.31])
    matcher = KeyframeOdometry()
    poses = [(0.0, 0.0, 0.0), (0.0, 0.0, 0.07), (0.08, -0.025, 0.11)]
    for i, expected in enumerate(poses):
        base_pose = np.array(expected)
        laser_xy_world = base_pose[:2] + rotation(base_pose[2]) @ mount[:2]
        laser_pose_world = np.r_[laser_xy_world, base_pose[2] + mount[2]]
        laser_points = world_to_local(world_points, laser_pose_world)
        base_points = laser_points @ rotation(mount[2]).T + mount[:2]

        actual = matcher.update(base_points, 2.0 + 0.1 * i)
        np.testing.assert_allclose(actual, base_pose, rtol=0.0, atol=2e-3)


def test_failed_match_preserves_pose_and_reference_for_next_scan():
    world_points = room_returns()
    matcher = KeyframeOdometry()
    matcher.update(world_points, 1.0)
    first_pose = np.array([0.05, 0.02, -0.04])
    matcher.update(world_to_local(world_points, first_pose), 1.1)

    # Even with enough returns, an unrelated scene has no valid overlap.
    with pytest.raises(ValueError):
        matcher.update(world_points + 15.0, 1.2)

    next_pose = np.array([0.12, 0.035, -0.07])
    actual = matcher.update(world_to_local(world_points, next_pose), 1.3)
    np.testing.assert_allclose(actual, next_pose, rtol=0.0, atol=2e-3)
