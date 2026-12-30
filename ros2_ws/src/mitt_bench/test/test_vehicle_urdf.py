# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""The URDF each vehicle runs on carries that vehicle's numbers.

For vehicle 0 (the estimates) and each vehicle overlay, mitt.urdf.xacro is
expanded the way sim.launch.py expands it, and the steer joints and wheels must
sit where mitt_dimensions.yaml with vehicles/vehicle<N>.yaml laid over it says:
wheelbase, track, wheel radius and steering limit. A xacro that stops reading
the overlay, or a URDF that places the wheels from anything but the YAML, fails
here instead of in the twin, where nothing complains. Misspelt overlay keys are
scripts/check_vehicle_dims.py's job.
"""

import os
import shutil
import subprocess

from ament_index_python.packages import get_package_share_directory, PackageNotFoundError
import pytest
import yaml

from mitt_bench.analysis import vehicle_geometry

KEYS = ('wheelbase', 'track_width', 'wheel_radius', 'steer_limit_deg')
VEHICLES = (0, 1, 2, 3)


def _share():
    try:
        return get_package_share_directory('mitt_description')
    except PackageNotFoundError:
        pytest.skip('mitt_description is not installed')


def _expected(share, vehicle):
    """The merged numbers for a vehicle, as xacro and vehicle_config.py merge them."""
    with open(os.path.join(share, 'config', 'mitt_dimensions.yaml')) as fh:
        dims = yaml.safe_load(fh)
    if vehicle:
        with open(os.path.join(share, 'config', 'vehicles', f'vehicle{vehicle}.yaml')) as fh:
            dims.update(yaml.safe_load(fh) or {})
    return {key: float(dims[key]) for key in KEYS}


def _expand(share, vehicle):
    xacro = shutil.which('xacro')
    if xacro is None:
        pytest.skip('xacro is not on PATH')
    result = subprocess.run(
        [xacro, os.path.join(share, 'urdf', 'mitt.urdf.xacro'), 'sim:=true', f'vehicle:={vehicle}'],
        capture_output=True, text=True, timeout=120)
    assert result.returncode == 0, result.stderr
    return result.stdout


@pytest.mark.parametrize('vehicle', VEHICLES)
def test_urdf_carries_the_vehicle_numbers(vehicle):
    share = _share()
    want = _expected(share, vehicle)
    got = vehicle_geometry(_expand(share, vehicle))
    for key in KEYS:
        assert got[key] == pytest.approx(want[key], abs=1e-6), \
            f'vehicle {vehicle}: URDF {key} {got[key]} but YAML {want[key]}'


def test_vehicle_2_runs_on_its_measured_numbers_not_the_estimates():
    """vehicle:=2 must not fall back to the estimates for a key it measured."""
    share = _share()
    estimates, measured = _expected(share, 0), _expected(share, 2)
    overridden = [key for key in KEYS if measured[key] != estimates[key]]
    assert overridden, 'vehicle2.yaml overrides none of the URDF geometry keys'
    got = vehicle_geometry(_expand(share, 2))
    for key in overridden:
        assert got[key] == pytest.approx(measured[key], abs=1e-6)
        assert got[key] != pytest.approx(estimates[key], abs=1e-6), f'{key} is still the estimate'


def _controller_params(share, vehicle):
    """The ackermann_steering_controller parameters the launch files hand to that vehicle."""
    import sys
    sys.path.insert(0, os.path.join(share, 'config'))
    import vehicle_config as vc

    try:
        ctrl = os.path.join(get_package_share_directory('mitt_control'), 'config',
                            'mitt_controllers.yaml')
    except PackageNotFoundError:
        pytest.skip('mitt_control is not installed')
    with open(vc.controllers_for(vehicle, share, ctrl)) as fh:
        return yaml.safe_load(fh)['ackermann_steering_controller']['ros__parameters']


@pytest.mark.parametrize('vehicle', VEHICLES)
def test_controller_and_urdf_agree_on_the_geometry(vehicle):
    """mitt_controllers.yaml says 'mitt_bringup checks the two agree at launch'; nothing did.

    The controller computes odometry and steering from its own copy of five numbers. If they drift
    from the URDF the twin simulates, odometry is wrong in the twin and nowhere does it complain.
    """
    share = _share()
    urdf = vehicle_geometry(_expand(share, vehicle))
    ctrl = _controller_params(share, vehicle)
    pairs = {'wheelbase': ('wheelbase',),
             'track_width': ('front_wheel_track', 'rear_wheel_track'),
             'wheel_radius': ('front_wheels_radius', 'rear_wheels_radius')}
    for key, names in pairs.items():
        for name in names:
            assert ctrl[name] == pytest.approx(urdf[key], abs=1e-6), \
                f'vehicle {vehicle}: controller {name} {ctrl[name]} but URDF {key} {urdf[key]}'
