#!/usr/bin/env python3
"""
Apply the Trace Compass ROS 2 message-flow link rules to a ros2_tracing trace.

Trace loading reuses tracetools_analysis.loading.load_file + tracetools_read accessors.
The link rules are those of the Trace Compass incubator ROS 2 plugin (the article's analysis):
  * Ros2MessagesStateProvider: a subscription callback instance spans [rmw_take, callback_end];
    a publication on the same thread inside a callback -> callback-publication link.
  * Ros2PublicationMessageFlowSegment.getWaitPartialSyncSegmentsBeforePublication: for every
    subscription in an annotated partial-sync link of the publisher, link the publication to the
    sub callback instance at the publication time or, if none, the previous one
    (Ros2MessagesUtil.getPreviousSubCallbackInstanceInterval); skip it if it is the same instance
    as the callback-publication link.
  * Publication <-> take matching: rmw_publish 'timestamp' == rmw_take 'source_timestamp', same topic.

For every publication of the synchronizer's output, the linked input messages are followed back
to the source node publication they came from, which gives the source tick index. This is compared
with the ground truth printed by the time_sync node ("synced tick_0=.. tick_1=..").
"""

import re
import sys
from collections import defaultdict

from tracetools_analysis.loading import load_file
from tracetools_read import get_event_name, get_event_timestamp, get_field, get_procname
from tracetools_read import get_event_pid, get_tid


def main(trace_dir: str, log_file: str) -> int:
    events = load_file(trace_dir, quiet=True)

    rcl_pub = {}        # (pid, rcl pub handle) -> topic
    rmw_to_rcl_pub = {}  # (pid, rmw pub handle) -> (pid, rcl pub handle)
    rcl_sub = {}        # (pid, rcl sub handle) -> topic
    rmw_to_rcl_sub = {}
    rclcpp_to_rcl_sub = {}
    cb_owner = {}       # (pid, callback) -> ('sub', key) | ('timer', key)
    links = []          # (type, [sub keys], [pub keys])
    pending_take = {}   # (pid, tid) -> take dict
    open_cb = {}        # (pid, tid, callback) -> start info
    sub_cb_instances = defaultdict(list)  # sub key -> [instance dicts]
    pubs = []           # publication dicts, in time order
    pub_stack = {}      # (pid, tid) -> currently open callback instance (for callback-pub links)

    for e in events:
        name = get_event_name(e)
        pid = get_event_pid(e)
        tid = get_tid(e)
        ts = get_event_timestamp(e)
        if name == 'ros2:rcl_publisher_init':
            key = (pid, get_field(e, 'publisher_handle'))
            rcl_pub[key] = get_field(e, 'topic_name')
            rmw_to_rcl_pub[(pid, get_field(e, 'rmw_publisher_handle'))] = key
        elif name == 'ros2:rcl_subscription_init':
            key = (pid, get_field(e, 'subscription_handle'))
            rcl_sub[key] = get_field(e, 'topic_name')
            rmw_to_rcl_sub[(pid, get_field(e, 'rmw_subscription_handle'))] = key
        elif name == 'ros2:rclcpp_subscription_init':
            rclcpp_to_rcl_sub[(pid, get_field(e, 'subscription'))] = \
                (pid, get_field(e, 'subscription_handle'))
        elif name == 'ros2:rclcpp_subscription_callback_added':
            cb_owner[(pid, get_field(e, 'callback'))] = \
                ('sub', rclcpp_to_rcl_sub[(pid, get_field(e, 'subscription'))])
        elif name == 'ros2:rclcpp_timer_callback_added':
            cb_owner[(pid, get_field(e, 'callback'))] = ('timer', (pid, get_field(e, 'timer_handle')))
        elif name in ('ros2:message_link_partial_sync', 'ros2:message_link_periodic_async'):
            links.append((
                name.split('message_link_')[1],
                [(pid, h) for h in get_field(e, 'subs')],
                [(pid, h) for h in get_field(e, 'pubs')],
            ))
        elif name == 'ros2:rmw_take' and get_field(e, 'taken'):
            pending_take[(pid, tid)] = {
                'ts': ts, 'sub': rmw_to_rcl_sub.get((pid, get_field(e, 'rmw_subscription_handle'))),
                'source_timestamp': get_field(e, 'source_timestamp')}
        elif name == 'ros2:callback_start':
            cb = (pid, get_field(e, 'callback'))
            owner = cb_owner.get(cb)
            inst = {'start': ts, 'owner': owner, 'pid': pid, 'tid': tid, 'pubs': []}
            if owner and owner[0] == 'sub':
                take = pending_take.pop((pid, tid), None)
                inst['take_ts'] = take['ts'] if take else ts
                inst['source_timestamp'] = take['source_timestamp'] if take else None
            open_cb[(pid, tid, cb)] = inst
            pub_stack[(pid, tid)] = inst
        elif name == 'ros2:callback_end':
            cb = (pid, get_field(e, 'callback'))
            inst = open_cb.pop((pid, tid, cb), None)
            if inst is None:
                continue
            inst['end'] = ts
            pub_stack.pop((pid, tid), None)
            if inst['owner'] and inst['owner'][0] == 'sub':
                sub_cb_instances[inst['owner'][1]].append(inst)
        elif name == 'ros2:rmw_publish':
            key = rmw_to_rcl_pub.get((pid, get_field(e, 'rmw_publisher_handle')))
            if key is None:
                continue
            p = {'ts': ts, 'pub': key, 'topic': rcl_pub[key],
                 'timestamp': get_field(e, 'timestamp'), 'pid': pid, 'procname': get_procname(e),
                 'callback': pub_stack.get((pid, tid))}
            pubs.append(p)

    # Index of each publication per publisher (source tick index for the source node)
    count = defaultdict(int)
    for p in pubs:
        p['index'] = count[p['pub']]
        count[p['pub']] += 1
    pub_by_msg = {(p['topic'], p['timestamp']): p for p in pubs}

    def origin_tick(sub_inst):
        """Follow a received message back to the timer-driven source publication."""
        p = pub_by_msg.get((rcl_sub[sub_inst['owner'][1]], sub_inst['source_timestamp']))
        while p is not None:
            cb = p['callback']
            if cb is None or cb['owner'][0] == 'timer':
                return p['index'], p['topic']
            p = pub_by_msg.get((rcl_sub[cb['owner'][1]], cb['source_timestamp']))
        return None, None

    def instance_at_or_before(sub_key, t):
        best = None
        for inst in sub_cb_instances[sub_key]:
            if inst['take_ts'] <= t <= inst['end']:
                return inst
            if inst['end'] < t:
                best = inst
        return best

    print(f'trace: {trace_dir}')
    print(f'message link annotations: {[(t, [rcl_sub[s] for s in subs], [rcl_pub[p] for p in ps]) for t, subs, ps in links]}')

    truth = [tuple(int(x) for x in m) for m in
             re.findall(r'synced tick_0=(\d+) tick_1=(\d+)', open(log_file).read())]
    out = [p for p in pubs if p['topic'] == '/topic_c']
    n_ok = n_bad = 0
    link_counts = defaultdict(int)
    rows = []
    for i, p in enumerate(out):
        inputs = {}
        # callback-publication link
        if p['callback'] is not None and p['callback']['owner'][0] == 'sub':
            inputs[rcl_sub[p['callback']['owner'][1]]] = ('callback-pub', p['callback'])
        # partial-sync wait links
        for ltype, lsubs, lpubs in links:
            if ltype != 'partial_sync' or p['pub'] not in lpubs:
                continue
            for s in lsubs:
                inst = instance_at_or_before(s, p['ts'])
                if inst is None or inst is p['callback']:
                    continue
                inputs[rcl_sub[s]] = ('partial-sync', inst)
        link_counts[len(inputs)] += 1
        ticks = {topic: origin_tick(inst)[0] for topic, (_, inst) in inputs.items()}
        traced = (ticks.get('/topic_a'), ticks.get('/topic_b'))
        expected = truth[i] if i < len(truth) else None
        ok = expected is not None and traced == expected
        n_ok += ok
        n_bad += (expected is not None and not ok)
        rows.append((i, {t: k for t, (k, _) in inputs.items()}, traced, expected, ok))

    print(f'/topic_c publications: {len(out)}, ground-truth lines: {len(truth)}')
    print(f'input links per publication: {dict(link_counts)}')
    for i, kinds, traced, expected, ok in rows[:8]:
        print(f'  pub #{i:2d} links={kinds} traced(a,b)={traced} actual(a,b)={expected} '
              f'{"OK" if ok else "MISMATCH"}')
    print(f'traced inputs == synchronized inputs: {n_ok}/{n_ok + n_bad}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1], sys.argv[2]))
