"""Pull the DBW, odometry, AMCL and goal streams out of a rosbag2 bag into CSV (for bag_dbw_timing.py).

Usage: python3 bag_extract.py <bag dir> <out dir>   (needs a sourced workspace for mitt_msgs)
"""
import sys, sqlite3, glob, csv, os, math
from rclpy.serialization import deserialize_message
from rosidl_runtime_py.utilities import get_message

bag, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
db = glob.glob(bag + '/*.db3')[0]
c = sqlite3.connect(db)
topics = {i: (n, t) for i, n, t in c.execute('select id, name, type from topics')}
want = {'/mitt/dbw/status', '/mitt/dbw/command', '/amcl_pose', '/goal_pose', '/odometry/filtered', '/cmd_vel'}
writers, files = {}, {}
def w(name, header):
    if name not in writers:
        f = open(os.path.join(out, name + '.csv'), 'w', newline=''); files[name] = f
        writers[name] = csv.writer(f); writers[name].writerow(header)
    return writers[name]
for tid, ts, data in c.execute('select topic_id, timestamp, data from messages order by timestamp'):
    n, t = topics[tid]
    if n not in want: continue
    m = deserialize_message(data, get_message(t))
    tb = ts / 1e9
    if n == '/mitt/dbw/status':
        st = m.stamp.sec + m.stamp.nanosec / 1e9
        w('status', ['t_bag', 't_stamp', 'angle', 'setpoint', 'wheel_speed', 'ticks', 'mode', 'faults']).writerow(
            [f'{tb:.6f}', f'{st:.6f}', m.steering_angle, m.steering_setpoint, m.wheel_speed, m.drive_ticks, m.mode, m.faults])
    elif n == '/mitt/dbw/command':
        st = m.stamp.sec + m.stamp.nanosec / 1e9
        w('command', ['t_bag', 't_stamp', 'steer', 'speed']).writerow([f'{tb:.6f}', f'{st:.6f}', m.steering_angle, m.speed])
    elif n == '/amcl_pose':
        p = m.pose.pose; yaw = 2 * math.atan2(p.orientation.z, p.orientation.w)
        w('amcl', ['t_bag', 'x', 'y', 'yaw']).writerow([f'{tb:.6f}', p.position.x, p.position.y, yaw])
    elif n == '/goal_pose':
        p = m.pose; yaw = 2 * math.atan2(p.orientation.z, p.orientation.w)
        w('goal', ['t_bag', 'x', 'y', 'yaw_deg']).writerow([f'{tb:.6f}', p.position.x, p.position.y, math.degrees(yaw)])
    elif n == '/odometry/filtered':
        p = m.pose.pose; yaw = 2 * math.atan2(p.orientation.z, p.orientation.w)
        w('odom', ['t_bag', 'x', 'y', 'yaw', 'vx', 'wz']).writerow([f'{tb:.6f}', p.position.x, p.position.y, yaw, m.twist.twist.linear.x, m.twist.twist.angular.z])
    elif n == '/cmd_vel':
        w('cmd_vel', ['t_bag', 'v', 'w']).writerow([f'{tb:.6f}', m.linear.x, m.angular.z])
for f in files.values(): f.close()
print(out, sorted(files))
