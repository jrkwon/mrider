"""Draw rqt_graph-style (nodes = ellipses, topics = boxes) PNG/SVG from dump_graph.py's JSON.
Usage: python3 draw_graph.py graph.json OUT_DIR      (needs graphviz `dot`; the .dot sources are not kept)
Hidden like rqt_graph's defaults: /rosout, /parameter_events, action/service internals, bond,
lifecycle transition events, ros2cli/rviz helper nodes and tf2 listener helper nodes."""
import json, re, subprocess, sys, os, tempfile
g = json.load(open(sys.argv[1])); out = sys.argv[2]; os.makedirs(out, exist_ok=True)

HIDE_TOPIC = re.compile(r'^/rosout$|^/parameter_events$|/_action/|/transition_event$|^/bond$|/describe_parameters|'
                        r'_updates$|/clicked_point$|/visualization_marker|/published_footprint$|/footprint$|'
                        r'^/diagnostics$|/costmap_raw$|/costmap_updates$|/speed_limit$|/cmd_vel_teleop$|/preempt_teleop$|'
                        r'/plan_smoothed$|/robot_description_semantic$|/evaluation$|/received_global_plan$|/lookahead_')
HIDE_NODE = re.compile(r'^/_ros2cli|^/transform_listener_impl|_rclcpp_node$|^/SlamToolbox|^/rviz_navigation_dialog|^/graph_dump')

SUB = {  # subsystem: (color, nodes)
 'dbw':   ('#f4cccc', ['/mitt_dbw', '/mitt_hardware', '/controller_manager', '/ackermann_steering_controller',
                       '/joint_state_broadcaster', '/robot_state_publisher']),
 'cmd':   ('#fce5cd', ['/joy_node', '/teleop_twist_joy_node', '/twist_mux', '/zero_sign_filter']),
 'loc':   ('#d9ead3', ['/rplidar', '/ekf_filter_node', '/amcl', '/map_server', '/lifecycle_manager_localization']),
 'nav':   ('#cfe2f3', ['/bt_navigator', '/planner_server', '/controller_server', '/smoother_server', '/behavior_server',
                       '/velocity_smoother', '/waypoint_follower', '/global_costmap/global_costmap',
                       '/local_costmap/local_costmap', '/lifecycle_manager_navigation']),
 'ui':    ('#ead1dc', ['/rviz', '/mitt_overlay']),
}
LABEL = {'dbw': 'DBW / ros2_control (Teensy <-> laptop)', 'cmd': 'Command path (teleop, mux)',
         'loc': 'Sensors + localization (LiDAR, EKF, AMCL, map)', 'nav': 'Nav2', 'ui': 'RViz + text overlays'}
NOTE = {'/mitt_dbw': 'mitt_dbw\\n(Teensy 4.1, micro-ROS)', '/mitt_hardware': 'mitt_hardware\\n(ros2_control plugin)',
        '/mitt_overlay': 'mitt_overlay\\n(mitt_real.sh overlay)'}
node_sub = {n: k for k, (_, ns) in SUB.items() for n in ns}

nodes = {x['name']: x for x in g['nodes'] if not HIDE_NODE.search(x['name'])}
def topics_of(n, kind): return [t for t, _ in nodes[n][kind] if not HIDE_TOPIC.search(t)]
pubs = {n: topics_of(n, 'pubs') for n in nodes}; subs = {n: topics_of(n, 'subs') for n in nodes}
ttype = {t: v[0].split('/')[-1] for t, v in g['topics'].items()}
_np = {}; _ns = {}
for n in nodes:
    for t in pubs[n]: _np[t] = _np.get(t, 0) + 1
    for t in subs[n]: _ns[t] = _ns.get(t, 0) + 1
def live(t): return _np.get(t, 0) > 0 and _ns.get(t, 0) > 0
for n in nodes:
    pubs[n] = [t for t in pubs[n] if live(t)]; subs[n] = [t for t in subs[n] if live(t)]
def q(s): return '"' + s + '"'

def draw(name, focus, title, context=True, inproc_labels=True):
    """focus: nodes drawn in full. context: also draw nodes on the far side of each topic, greyed."""
    focus = [n for n in focus if n in nodes]
    tops = set()
    for n in focus: tops |= set(pubs[n]) | set(subs[n])
    # drop topics nobody else uses and that are pure leaves when zoomed (keep if pub->sub inside focus)
    show = set(focus)
    if context:
        for n in nodes:
            if n not in show and (set(pubs[n]) | set(subs[n])) & tops: show.add(n)
    L = ['digraph G {', 'rankdir=LR; splines=true; nodesep=0.25; ranksep=0.9; fontname="Helvetica";',
         f'labelloc=t; label="{title}"; fontsize=22;',
         'node [fontname="Helvetica", fontsize=11]; edge [color="#555555", arrowsize=0.7];']
    for k, (col, ns) in SUB.items():
        members = [n for n in ns if n in show]
        if not members: continue
        L.append(f'subgraph cluster_{k} {{ label="{LABEL[k]}"; style="rounded,filled"; fillcolor="{col}33"; color="{col}"; fontsize=14;')
        for n in members:
            grey = n not in focus
            L.append(f'{q("N"+n)} [label="{NOTE.get(n, n.lstrip("/"))}", shape=ellipse, style=filled, '
                     f'fillcolor="{"#eeeeee" if grey else col}", fontcolor="{"#888888" if grey else "black"}", '
                     f'color="{"#bbbbbb" if grey else "black"}", penwidth={1 if grey else 1.6}];')
        L.append('}')
    for n in show:
        if n not in node_sub:
            L.append(f'{q("N"+n)} [label="{n.lstrip("/")}", shape=ellipse, style=filled, fillcolor="#eeeeee", fontcolor="#888888", color="#bbbbbb"];')
    for t in sorted(tops):
        L.append(f'{q("T"+t)} [label="{t}\\n[{ttype.get(t, "?")}]", shape=box, style="rounded,filled", fillcolor="white", fontsize=10];')
    for n in show:
        for t in pubs[n]:
            if t in tops: L.append(f'{q("N"+n)} -> {q("T"+t)}' + (' [color="#bbbbbb"]' if n not in focus else '') + ';')
        for t in subs[n]:
            if t in tops: L.append(f'{q("T"+t)} -> {q("N"+n)}' + (' [color="#bbbbbb"]' if n not in focus else '') + ';')
    inproc = [('/controller_manager', '/mitt_hardware', 'loads', 'forward'),
              ('/controller_manager', '/ackermann_steering_controller', 'loads', 'forward'),
              ('/controller_manager', '/joint_state_broadcaster', 'loads', 'forward'),
              ('/mitt_hardware', '/ackermann_steering_controller', 'state / command interfaces', 'both'),
              ('/mitt_hardware', '/joint_state_broadcaster', '', 'forward')]
    for a, b, lab, d in inproc:
        if a in show and b in show:
            L.append(f'{q("N"+a)} -> {q("N"+b)} [style=dashed, color="#cc0000", fontcolor="#cc0000", fontsize=9, dir={d}, '
                     f'xlabel="{lab if inproc_labels else ""}", constraint=false];')
    L.append('}')
    dotf = os.path.join(tempfile.gettempdir(), f'ros_graph_{name}.dot'); open(dotf, 'w').write('\n'.join(L))
    for fmt, extra in (('png', ['-Gdpi=130']), ('svg', [])):
        subprocess.run(['dot', '-T' + fmt, *extra, dotf, '-o', os.path.join(out, f'{name}.{fmt}')], check=True)
    print(name, len(focus), 'focus nodes', len(show), 'shown', len(tops), 'topics')

draw('00_overview', [n for n in nodes], 'vehicle 2 real-car stack: rqt_graph style overview (2026-12-20, ros/real-car f5e7f7c + mitt_overlay a5ee589)\\nellipse = node, box = topic [type], red dashed = ros2_control in-process link (not a topic)', context=False, inproc_labels=False)
draw('01_dbw_ros2_control', SUB['dbw'][1], 'Zoom 1: DBW link and ros2_control\\nred dashed = ros2_control in-process link (not a topic)')
draw('02_command_path', SUB['cmd'][1] + ['/velocity_smoother'], 'Zoom 2: command path (F710 / Nav2 -> twist_mux -> controller)')
draw('03_localization', SUB['loc'][1], 'Zoom 3: sensors and localization')
draw('04_nav2', SUB['nav'][1], 'Zoom 4: Nav2')
draw('05_overlay', SUB['ui'][1][1:], 'Zoom 5: RViz text overlays (mitt_overlay reads only; Nav2 action topics hidden like rqt_graph)')
