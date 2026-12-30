"""Dump the live ROS 2 graph (nodes, topics, pub/sub edges) to JSON, like rqt_graph 'Nodes/Topics (all)'.

Usage (stack running, after source setup_env.sh):
    python3 dump_graph.py graph.json
Add nodes from a partial run into an earlier full dump (e.g. a node added after the full dump was taken,
started alone in an isolated domain):
    python3 dump_graph.py graph.json --into graph.json --only /mitt_overlay /rviz --note "..."
  --into BASE   merge into BASE: a node already there gets the union of its pubs/subs, a new node is added,
                topic types are added; the result is written to the output file
  --only NODE   keep only these nodes from this run
  --note TEXT   appended to the JSON's 'sources' list (what was dumped when, from which commit)
Then draw: python3 draw_graph.py graph.json ."""
import argparse, json, sys, time, rclpy
from rclpy.node import Node

ap = argparse.ArgumentParser()
ap.add_argument('out'); ap.add_argument('--into'); ap.add_argument('--only', nargs='*'); ap.add_argument('--note')
a = ap.parse_args()

rclpy.init(); n = Node('graph_dump_probe')
time.sleep(3.0)  # let discovery settle
for _ in range(5): rclpy.spin_once(n, timeout_sec=0.2)
nodes = [(nm, ns) for nm, ns in n.get_node_names_and_namespaces() if nm != 'graph_dump_probe']
out = {'nodes': [], 'topics': {}}
for nm, ns in nodes:
    full = (ns.rstrip('/') + '/' + nm) if ns != '/' else '/' + nm
    if a.only and full not in a.only: continue
    try:
        pubs = n.get_publisher_names_and_types_by_node(nm, ns)
        subs = n.get_subscriber_names_and_types_by_node(nm, ns)
    except Exception as e:
        print('skip', full, e, file=sys.stderr); continue
    out['nodes'].append({'name': full, 'pubs': [[t, ty] for t, ty in pubs], 'subs': [[t, ty] for t, ty in subs]})
for t, types in n.get_topic_names_and_types():
    out['topics'][t] = types
n.destroy_node(); rclpy.shutdown()

if a.into:
    base = json.load(open(a.into))
    have = {x['name']: x for x in base['nodes']}
    for x in out['nodes']:
        if x['name'] in have:
            for k in ('pubs', 'subs'):
                have[x['name']][k] += [e for e in x[k] if e not in have[x['name']][k]]
        else:
            base['nodes'].append(x)
    for t, ty in out['topics'].items(): base['topics'].setdefault(t, ty)
    out = base
if a.note: out.setdefault('sources', []).append(a.note)
json.dump(out, open(a.out, 'w'), indent=1)
print(len(out['nodes']), 'nodes', len(out['topics']), 'topics')
