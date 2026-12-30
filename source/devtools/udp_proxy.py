# SPDX-License-Identifier: GPL-3.0-or-later
"""A bad network on this PC, for netplay tests: a UDP proxy between a joiner and a host with loss, delay and jitter.

    udp_proxy.py <listen port> <host port> [--loss percent] [--rtt ms] [--jitter ms] [--seed n]

The joiner connects to 127.0.0.1:<listen port>; the host sees the proxy as its peer. Every packet, in both
directions, is dropped with the given chance and otherwise held for rtt/2 plus or minus jitter milliseconds
(never negative). Loopback only: nothing leaves this PC."""
import argparse, heapq, random, socket, threading, time


class Proxy:
    def __init__(self, listen_port, host_port, loss=0.0, rtt=0.0, jitter=0.0, seed=1):
        self.host = ("127.0.0.1", host_port)
        self.loss, self.one_way, self.jitter = loss / 100.0, rtt / 2000.0, jitter / 1000.0
        self.rng = random.Random(seed)
        self.front = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)  # the joiner's side
        self.front.bind(("127.0.0.1", listen_port))
        self.back = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)   # the host's side
        self.back.bind(("127.0.0.1", 0))
        self.port = self.front.getsockname()[1]
        self.joiner = None
        self.queue, self.order, self.ready = [], 0, threading.Condition()
        self.stats = {"to_host": 0, "to_joiner": 0, "dropped_to_host": 0, "dropped_to_joiner": 0}
        self.deaf = None       # "host" or "join": nothing arrives at that side (a firewall)
        self.cut = False       # True: everything is dropped (a pulled cable)
        self.running = True
        self.threads = [threading.Thread(target=target, daemon=True) for target in
                        (lambda: self.receive(self.front, True), lambda: self.receive(self.back, False), self.deliver)]
        for thread in self.threads:
            thread.start()

    def receive(self, sock, to_host):
        sock.settimeout(0.2)
        while self.running:
            try:
                data, source = sock.recvfrom(4096)
            except socket.timeout:
                continue
            except OSError:  # Windows: "connection reset" after a datagram to a port nobody listens on
                continue
            if source[0] != "127.0.0.1" or (not to_host and source != self.host):
                continue
            with self.ready:
                if to_host:
                    if self.joiner and source != self.joiner:
                        continue
                    self.joiner = source
                if self.cut or self.deaf == ("host" if to_host else "join") or self.rng.random() < self.loss:
                    self.stats["dropped_to_host" if to_host else "dropped_to_joiner"] += 1
                    continue
                self.stats["to_host" if to_host else "to_joiner"] += 1
                due = time.perf_counter() + max(0, self.one_way + self.rng.uniform(-self.jitter, self.jitter))
                self.order += 1
                heapq.heappush(self.queue, (due, self.order, to_host, data))
                self.ready.notify()

    def deliver(self):
        while self.running:
            with self.ready:
                if not self.running:
                    return
                if not self.queue:
                    self.ready.wait()
                    continue
                delay = self.queue[0][0] - time.perf_counter()
                if delay > 0:
                    self.ready.wait(delay)
                    continue
                item = heapq.heappop(self.queue)
            try:
                if item[2]:
                    self.back.sendto(item[3], self.host)
                elif self.joiner:
                    self.front.sendto(item[3], self.joiner)
            except OSError:
                pass

    def close(self):
        with self.ready:
            self.running = False
            self.ready.notify()
        for thread in self.threads:
            thread.join()
        self.front.close()
        self.back.close()


if __name__ == "__main__":
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("listen_port", type=int), a.add_argument("host_port", type=int)
    a.add_argument("--loss", type=float, default=0), a.add_argument("--rtt", type=float, default=0)
    a.add_argument("--jitter", type=float, default=0), a.add_argument("--seed", type=int, default=1)
    o = a.parse_args()
    p = Proxy(o.listen_port, o.host_port, o.loss, o.rtt, o.jitter, o.seed)
    print(f"proxy 127.0.0.1:{p.port} -> 127.0.0.1:{o.host_port}: loss {o.loss} %, round trip {o.rtt} ms, jitter {o.jitter} ms", flush=True)
    try:
        while True:
            time.sleep(5)
            print(p.stats, flush=True)
    except KeyboardInterrupt:
        p.close()
