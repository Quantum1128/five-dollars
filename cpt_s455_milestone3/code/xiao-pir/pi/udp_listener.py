'''
unused, jake has his own script
'''

# #!/usr/bin/env python3
# """Receive JSON datagrams from the XIAO PIR node (UDP variant).

# Run on the Pi:  python3 udp_listener.py
# Optional: forward each event into Mosquitto anyway with
#     mosquitto_pub -t home/xiao-pir/motion -m ON
# from on_motion() below, if you later want both paths.
# """
# import json
# import socket
# from datetime import datetime

# PORT = 5005
# last_seq = {}  # node -> last seq seen, for de-duplicating the 3x repeats


# def on_motion(node: str, active: bool) -> None:
#     print(f"{datetime.now():%H:%M:%S}  {node}: motion {'ON' if active else 'OFF'}")


# def main() -> None:
#     sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
#     sock.bind(("0.0.0.0", PORT))
#     print(f"listening on udp/{PORT}")
#     while True:
#         data, addr = sock.recvfrom(512)
#         try:
#             msg = json.loads(data)
#         except json.JSONDecodeError:
#             continue
#         node, seq = msg.get("node", addr[0]), msg.get("seq")
#         if last_seq.get(node) == seq:
#             continue  # duplicate repeat
#         last_seq[node] = seq

#         if msg.get("event") == "motion":
#             on_motion(node, bool(msg["motion"]))
#         else:
#             print(f"{datetime.now():%H:%M:%S}  {node}: {msg['event']} rssi={msg.get('rssi')}")


# if __name__ == "__main__":
#     main()
