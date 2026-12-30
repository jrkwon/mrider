#!/usr/bin/env python3
# Copyright 2026 MRider contributors
# SPDX-License-Identifier: Apache-2.0
"""Dry check of real.launch.py and real_stack.launch.py. Starts NO node.

사용법 (빌드한 워크스페이스에서, 차와 연결하지 않아도 된다):

    cd ros2_ws && source setup_env.sh
    python3 ../docs/03_validation/06_ros_stack/check_real_launch.py

- 결과는 검사마다 PASS/FAIL 한 줄. 하나라도 FAIL이면 종료 코드 1.
- generate_launch_description()과 OpaqueFunction만 평가한다. Node, ExecuteProcess는 만들기만 하고
  실행하지 않는다. 실행하는 프로세스는 xacro(robot_description) 하나다.
- 이 프로세스 안에서만 ROS_DOMAIN_ID와 ROS_LOCALHOST_ONLY를 바꾼다(실차 셸처럼 12, 0). DDS 참가자는 만들지 않는다.
- vehicle_config가 만드는 파라미터 파일은 임시 디렉터리에 쓴다.
"""
import importlib.util
import os
import sys
import tempfile
import traceback

from ament_index_python.packages import get_package_share_directory
from launch import LaunchContext, LaunchDescription
from launch.actions import (DeclareLaunchArgument, IncludeLaunchDescription, OpaqueFunction,
                            Shutdown, LogInfo)
from launch.utilities import normalize_to_list_of_substitutions, perform_substitutions
from launch_ros.actions import Node
from launch_ros.utilities import evaluate_parameters

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
CAL = os.path.join(REPO, "config", "calibration")
TMP = tempfile.mkdtemp(prefix="mitt_real_launch_check_")
tempfile.tempdir = TMP  # vehicle_config writes its generated parameter files here
os.environ["ROS_DOMAIN_ID"] = "12"  # vehicle 2, this process only
os.environ["ROS_LOCALHOST_ONLY"] = "0"  # what the guide exports on the vehicle laptop
results = []


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def context_for(ld, overrides):
    ctx = LaunchContext()
    for e in ld.entities:
        if isinstance(e, DeclareLaunchArgument):
            e.visit(ctx)
    for k, v in overrides.items():
        ctx.launch_configurations[k] = v
    return ctx


def check(name, fn):
    try:
        msg = fn()
        results.append((True, name, msg or ""))
    except Exception as e:  # noqa
        results.append((False, name, f"{type(e).__name__}: {e}\n{traceback.format_exc()}"))


share = get_package_share_directory("mitt_bringup")
real = load(os.path.join(share, "launch", "real.launch.py"), "real_launch")
stack = load(os.path.join(share, "launch", "real_stack.launch.py"), "real_stack_launch")
base = dict(vehicle="2", agent="false", lidar="false", camera="false")


def gen():
    for m in (real, stack):
        ld = m.generate_launch_description()
        assert isinstance(ld, LaunchDescription)
    args = [e.name for e in stack.generate_launch_description().entities
            if isinstance(e, DeclareLaunchArgument)]
    return "generate_launch_description() OK for both; real_stack args: " + " ".join(args)


check("parse", gen)


def refused(actions):
    return [a for a in actions if isinstance(a, LogInfo)], any(isinstance(a, Shutdown) for a in actions)


def logtext(ctx, actions):
    return " | ".join(" ".join(s.perform(ctx) for s in a.msg) for a in actions
                      if isinstance(a, LogInfo))


def real_ok():
    ctx = context_for(real.generate_launch_description(), dict(base, calibration_dir=CAL))
    actions = real._bringup(ctx)
    _, shut = refused(actions)
    assert not shut, logtext(ctx, actions)
    rsp = [a for a in actions if isinstance(a, Node) and a.node_package == "robot_state_publisher"]
    assert len(rsp) == 1
    params = evaluate_parameters(ctx, rsp[0]._Node__parameters)  # runs xacro
    urdf = params[0]["robot_description"]
    for needle in ("mitt_hardware/MittSystem", '<param name="meters_per_tick">0.0178611</param>',
                   '<param name="wheelbase">0.535</param>', '<param name="vehicle">2</param>'):
        assert needle in urdf, needle
    kinds = sorted({type(a).__name__ + (":" + a.node_package if isinstance(a, Node) else "")
                    for a in actions})
    return "vehicle 2, explicit calibration_dir: not refused; xacro OK; actions " + ", ".join(kinds)


check("real.launch.py vehicle:=2 (ROS_DOMAIN_ID=12)", real_ok)


def real_refuses(overrides, needle, env_domain="12", env_localhost="0"):
    def f():
        old = os.environ.get("ROS_DOMAIN_ID"), os.environ.get("ROS_LOCALHOST_ONLY")
        os.environ["ROS_DOMAIN_ID"] = env_domain
        os.environ["ROS_LOCALHOST_ONLY"] = env_localhost
        try:
            ctx = context_for(real.generate_launch_description(), dict(base, **overrides))
            actions = real._bringup(ctx)
            _, shut = refused(actions)
            text = logtext(ctx, actions)
            assert shut, "not refused"
            assert needle in text, text
            return text.strip().splitlines()[-1].strip() if text.strip() else text
        finally:
            os.environ["ROS_DOMAIN_ID"], os.environ["ROS_LOCALHOST_ONLY"] = old
    return f


tmp = os.path.join(TMP, "cal")
os.makedirs(os.path.join(tmp, "v3"), exist_ok=True)
os.makedirs(os.path.join(tmp, "zero"), exist_ok=True)
os.makedirs(os.path.join(tmp, "empty"), exist_ok=True)
open(os.path.join(tmp, "v3", "odom.yaml"), "w").write("vehicle: 3\nmeters_per_tick: 0.01\n")
open(os.path.join(tmp, "zero", "odom.yaml"), "w").write("vehicle: 2\nmeters_per_tick: 0\n")
check("real refuses: odom.yaml of vehicle 3",
      real_refuses(dict(calibration_dir=os.path.join(tmp, "v3")), "not 2"))
check("real refuses: meters_per_tick 0",
      real_refuses(dict(calibration_dir=os.path.join(tmp, "zero")), "positive number"))
check("real refuses: no odom.yaml",
      real_refuses(dict(calibration_dir=os.path.join(tmp, "empty")), "does not exist"))


def default_calibration_dir():
    found = real._find_calibration_dir()
    if found is None:  # installed outside a clone: must refuse, saying so
        return real_refuses(dict(calibration_dir=""), "not found above")()
    assert os.path.samefile(found, CAL), (found, CAL)
    ctx = context_for(real.generate_launch_description(), dict(base, calibration_dir=""))
    actions = real._bringup(ctx)
    assert not any(isinstance(a, Shutdown) for a in actions), logtext(ctx, actions)
    return f"calibration_dir empty -> {found}"


check("real: calibration_dir default", default_calibration_dir)
check("real refuses: wrong domain", real_refuses(dict(calibration_dir=CAL), "ROS domain 12",
                                                  env_domain="0"))
check("real refuses: ROS_LOCALHOST_ONLY=1 (the agent ignores it)",
      real_refuses(dict(calibration_dir=CAL), "ROS_LOCALHOST_ONLY=0", env_localhost="1"))


def stack_run(overrides):
    ctx = context_for(stack.generate_launch_description(), dict(base, calibration_dir=CAL,
                                                                **overrides))
    return ctx, stack._stack(ctx)


def describe(actions, ctx=None):
    out = []
    for a in actions:
        if isinstance(a, IncludeLaunchDescription):
            loc = a.launch_description_source._LaunchDescriptionSource__location
            loc = "".join(x.perform(ctx) for x in loc) if ctx else str(loc)
            out.append("include:" + os.path.basename(loc))
        elif isinstance(a, Node):
            out.append("node:" + a.node_package)
        else:
            out.append(type(a).__name__)
    return out


def stack_ok(overrides, expect_first=None, expect=()):
    def f():
        ctx, actions = stack_run(overrides)
        d = describe(actions, ctx)
        assert "Shutdown" not in d, d
        names = [x for x in d if x != "LogInfo"]
        if expect_first:
            assert names[0] == expect_first, names
        for e in expect:
            assert e in d, (e, d)
        # visit the includes' own OpaqueFunctions (nav2.launch.py checks run here), nothing else
        notes = []
        for a in actions:
            if isinstance(a, IncludeLaunchDescription):
                for item in a.visit(ctx) or []:
                    if not hasattr(item, "entities"):
                        item.visit(ctx)  # SetLaunchConfiguration: the include's arguments
                        continue
                    for e in item.entities:
                        if isinstance(e, DeclareLaunchArgument):
                            e.visit(ctx)
                    for e in item.entities:
                        if isinstance(e, OpaqueFunction):
                            for r in e.visit(ctx) or []:
                                if isinstance(r, LogInfo):
                                    notes.append(" ".join(s.perform(ctx) for s in r.msg))
        if notes:
            names.append("[" + "; ".join(notes) + "]")
        return " ".join(names)
    return f


check("stack default (teleop + ekf)", stack_ok({}, expect=["include:ekf.launch.py",
                                                         "include:teleop.launch.py"]))
check("stack slam:=true", stack_ok(dict(slam="true"), expect=["include:slam.launch.py"]))
mapfile = os.path.join(tmp, "map.yaml")
open(mapfile, "w").write("image: map.pgm\n")
check("stack localization + nav2 + rviz (nav2 first)",
      stack_ok(dict(localization="true", map=mapfile, nav2="true", rviz="true"),
               expect_first="include:nav2.launch.py",
               expect=["include:localization.launch.py", "node:rviz2"]))


def include_args(ctx, actions, launch_file):
    for a in actions:
        if isinstance(a, IncludeLaunchDescription):
            loc = a.launch_description_source._LaunchDescriptionSource__location
            if os.path.basename("".join(x.perform(ctx) for x in loc)) == launch_file:
                text = lambda x: perform_substitutions(  # noqa: E731
                    ctx, normalize_to_list_of_substitutions(x))
                return {text(k): text(v) for k, v in a.launch_arguments}
    raise AssertionError(f"no include of {launch_file}")


def stack_pad_args():
    ctx, actions = stack_run({})
    default = include_args(ctx, actions, "teleop.launch.py")
    assert "axis_angular" not in default, default  # teleop.launch.py's own default (X mode)
    ctx, actions = stack_run(dict(axis_angular="2", scale_linear="0.3"))
    given = include_args(ctx, actions, "teleop.launch.py")
    assert given.get("axis_angular") == "2" and given.get("scale_linear") == "0.3", given
    assert given.get("use_sim_time") == "false", given
    return "default: " + str(sorted(default.items())) + "; given: " + str(sorted(given.items()))


check("stack passes the pad arguments to teleop (axis_angular:=2)", stack_pad_args)
check("stack ekf:=false = real + teleop only",
      stack_ok(dict(ekf="false"), expect=["include:teleop.launch.py"]))


def stack_ekf_false_has_no_ekf():
    ctx, actions = stack_run(dict(ekf="false"))
    d = describe(actions, ctx)
    assert not any(x.startswith("include:") and x != "include:teleop.launch.py"
                   and x != "include:twist_mux.launch.py" for x in d), d
    return " ".join(x for x in d if x != "LogInfo")


check("stack ekf:=false: no ekf/slam/localization include", stack_ekf_false_has_no_ekf)


def stack_raises(overrides, needle):
    def f():
        try:
            stack_run(overrides)
        except RuntimeError as e:
            assert needle in str(e), str(e)
            return str(e)
        raise AssertionError("did not raise")
    return f


check("stack refuses slam+localization", stack_raises(dict(slam="true", localization="true",
                                                           map=mapfile), "Pick one"))
check("stack refuses localization without map", stack_raises(dict(localization="true"),
                                                             "absolute"))
check("stack refuses relative map", stack_raises(dict(localization="true", map="map.yaml"),
                                                 "absolute"))
check("stack refuses nav2 alone", stack_raises(dict(nav2="true"), "needs map -> odom"))
check("stack refuses ekf:=false with slam", stack_raises(dict(ekf="false", slam="true"),
                                                       "odom -> base_link"))


def stack_passes_real_refusal():
    old = os.environ["ROS_DOMAIN_ID"]
    os.environ["ROS_DOMAIN_ID"] = "0"
    try:
        ctx, actions = stack_run(dict(slam="true"))
    finally:
        os.environ["ROS_DOMAIN_ID"] = old
    d = describe(actions)
    assert d == ["LogInfo", "Shutdown"], d
    return "wrong domain -> only real.launch.py's refusal (LogInfo, Shutdown), no include"


check("stack: real refusal comes alone", stack_passes_real_refusal)


ok = all(r[0] for r in results)
for good, name, msg in results:
    print(("PASS " if good else "FAIL ") + name + ("\n     " + msg if msg else ""))
sys.exit(0 if ok else 1)
