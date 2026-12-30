# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
from setuptools import setup

package_name = 'mitt_bench'

setup(
    name=package_name,
    version='0.1.0',
    packages=[package_name],
    data_files=[
        ('share/ament_index/resource_index/packages', ['resource/' + package_name]),
        ('share/' + package_name, ['package.xml']),
    ],
    install_requires=['setuptools'],
    zip_safe=True,
    maintainer='SeokJaeKim',
    maintainer_email='seokjaekim@hanyang.ac.kr',
    description="MITT acceptance measurements: the twin's side of the sim-vs-real comparison",
    license='Apache-2.0',
    tests_require=['pytest'],
    entry_points={
        'console_scripts': [
            'sim_vs_real = mitt_bench.sim_vs_real:main',
            'make_course = mitt_bench.course:main',
            'make_map_world = mitt_bench.map_world:main',
            'drive_course = mitt_bench.drive_course:main',
            'launch_inventory = mitt_bench.launch_inventory:main',
            'twin_launch_check = mitt_bench.twin_launch_check:main',
            'record_course = mitt_bench.record_course:main',
            'map_quality = mitt_bench.map_quality:main',
            'slam_rehearsal = mitt_bench.slam_rehearsal:main',
            'odometry_rehearsal = mitt_bench.odometry_rehearsal:main',
            'nav2_rehearsal = mitt_bench.nav2_rehearsal:main',
        ],
    },
)
