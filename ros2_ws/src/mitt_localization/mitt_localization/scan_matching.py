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

"""Planar keyframe scan odometry, adapted from mrider_navigation_sim."""

from collections import deque
import math

import numpy as np
from scipy.spatial import cKDTree


def _rotation(yaw):
    cosine, sine = math.cos(yaw), math.sin(yaw)
    return np.array([[cosine, -sine], [sine, cosine]])


def _jacobian(points, normals):
    # Point-to-line residual derivatives with respect to x, y, yaw.
    yaw = points[:, 0] * normals[:, 1] - points[:, 1] * normals[:, 0]
    return np.column_stack((normals, yaw))


class _Reference:
    """An accepted observation and its pose in odom."""

    def __init__(self, points, pose, stamp):
        self.points = points.copy()
        self.pose = pose.copy()
        self.stamp = stamp
        self.tree = cKDTree(self.points)
        _, index = self.tree.query(self.points, k=7)
        patches = self.points[index]
        centered = patches - patches.mean(axis=1, keepdims=True)
        covariance = np.einsum('nki,nkj->nij', centered, centered)
        _, vectors = np.linalg.eigh(covariance)
        self.normals = vectors[:, :, 0]
        if np.linalg.cond(_jacobian(self.points, self.normals)) > 1000:
            raise ValueError('Scan geometry does not constrain planar motion')

    def matches(self, moved):
        distances, indices = self.tree.query(moved)
        cutoff = min(0.35, max(1e-6, np.quantile(distances, 0.9)))
        keep = distances <= cutoff
        return keep, indices[keep], distances[keep]

    def register(self, points, guess, max_translation):
        """Fit points to this reference and return their absolute odom pose."""
        basis = _rotation(self.pose[2])
        translation = basis.T @ (guess[:2] - self.pose[:2])
        rotation = _rotation(guess[2] - self.pose[2])
        for iteration in range(30):
            moved = points @ rotation.T + translation
            keep, indices, _ = self.matches(moved)
            if len(indices) < 40:
                raise ValueError('Too few corresponding surfaces')
            normals = self.normals[indices]
            residuals = np.sum(normals * (self.points[indices] - moved[keep]), axis=1)
            design = _jacobian(moved[keep], normals)
            # Start with a wide basin, then suppress moving foreground returns.
            if iteration >= 2:
                mad = np.median(np.abs(residuals - np.median(residuals)))
                scale = max(0.03, 0.1 * 0.6 ** (iteration - 2), 4.685 * 1.4826 * mad)
                root_weights = np.maximum(0., 1. - (residuals / scale) ** 2)
                if np.count_nonzero(root_weights) < 40:
                    raise ValueError('Too few stationary surfaces')
                design *= root_weights[:, None]
                residuals *= root_weights
            if np.linalg.cond(design) > 1000:
                raise ValueError('Matched surfaces do not constrain planar motion')
            delta = np.linalg.lstsq(design, residuals, rcond=None)[0]
            update = _rotation(delta[2])
            rotation = update @ rotation
            translation = update @ translation + delta[:2]
            if iteration >= 6 and np.linalg.norm(delta) < 1e-6:
                break

        moved = points @ rotation.T + translation
        keep, indices, distances = self.matches(moved)
        if len(indices) < max(60, math.ceil(0.7 * len(points))):
            raise ValueError('Insufficient overlap between scans')
        if np.linalg.cond(_jacobian(moved[keep], self.normals[indices])) > 1000:
            raise ValueError('Final fit does not constrain planar motion')
        inliers = np.sort(distances)[:int(0.8 * len(distances))]
        rmse = np.sqrt(np.mean(inliers ** 2))
        yaw = math.atan2(rotation[1, 0], rotation[0, 0])
        if rmse > 0.08 or np.linalg.norm(translation) > max_translation or abs(yaw) > 0.3:
            raise ValueError('Scan fit exceeds residual or displacement limit')
        return np.r_[self.pose[:2] + basis @ translation, self.pose[2] + yaw]


class KeyframeOdometry:
    """Estimate x, y and yaw from successive 2D point clouds in the base frame."""

    def __init__(self):
        self._keyframe = None
        self._recent = deque(maxlen=2)
        self._pose = np.zeros(3)

    def _recover(self, points, stamp):
        # Two fresh, independent fits must agree before replacing a lost keyframe.
        if len(self._recent) < 2 or stamp - self._recent[0].stamp > 0.5:
            raise ValueError('Insufficient recent scans to recover a lost match')
        older, newer = (ref.register(points, self._pose, 0.25) for ref in self._recent)
        yaw_gap = math.remainder(older[2] - newer[2], 2 * math.pi)
        if np.linalg.norm(older[:2] - newer[:2]) > 0.02 or abs(yaw_gap) > 0.01:
            raise ValueError('Recent scan fits disagree')
        return newer

    def update(self, points, stamp):
        """Accept a timestamped scan or raise ValueError without changing the pose."""
        points = np.asarray(points, dtype=float)
        if points.ndim != 2 or points.shape[1] != 2 or len(points) < 60:
            raise ValueError('A scan needs at least 60 planar returns')
        if not np.isfinite(points).all() or not math.isfinite(stamp):
            raise ValueError('Nonfinite scan or timestamp')
        if self._recent and stamp <= self._recent[-1].stamp:
            raise ValueError('Scan timestamp must increase')

        try:
            new_keyframe = self._keyframe is None
            pose = self._pose
            if self._keyframe is not None:
                try:
                    pose = self._keyframe.register(points, self._pose, 0.8)
                    offset = pose - self._keyframe.pose
                    new_keyframe = np.linalg.norm(offset[:2]) >= 0.5 or abs(offset[2]) >= 0.15
                except ValueError:
                    pose = self._recover(points, stamp)
                    new_keyframe = True
            accepted = _Reference(points, pose, stamp)
        except np.linalg.LinAlgError as error:
            raise ValueError('Ill-conditioned scan fit') from error
        if new_keyframe:
            self._keyframe = accepted
        self._recent.append(accepted)
        self._pose = pose
        return pose.copy()
