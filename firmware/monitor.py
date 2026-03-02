#!/usr/bin/env python3
"""
monitor.py — Live sensor feed from the ESP32-S3 via MQTT.

Usage:
    python3 monitor.py
    python3 monitor.py --broker 192.168.1.161 --topic esp32/env_sensor/living_room
"""

import argparse
import json
import signal
import sys
import time

import paho.mqtt.client as mqtt

BROKER  = "192.168.1.161"
TOPIC   = "esp32/env_sensor/living_room"


def fmt_reading(r: dict) -> str:
    lines = []
    ts = time.strftime("%H:%M:%S")

    lines.append(f"┌─── {ts} ─────────────────────────────┐")

    # Air quality
    lines.append(f"│  ENS160  AQI={r.get('aqi_ens','?'):>2}  "
                 f"TVOC={r.get('tvoc','?'):>5} ppb  "
                 f"eCO2={r.get('eco2','?'):>5} ppm")
    lines.append(f"│  SCD40   CO2={r.get('co2_scd','?'):>5} ppm")

    # Temperature / humidity
    src  = r.get("temp_src", "?")
    temp = r.get("temp", float("nan"))
    rh   = r.get("rh",   float("nan"))
    lines.append(f"│  Temp    {temp:>6.2f} °C   RH {rh:>5.2f} %   (src: {src})")

    # Particulates
    lines.append(f"│  PM      1.0={r.get('pm1','?'):>3}  "
                 f"2.5={r.get('pm25','?'):>3}  "
                 f"10={r.get('pm10','?'):>3} µg/m³   "
                 f"AQI={r.get('aqi_pms','?'):>3}   "
                 f"HCHO={r.get('hcho','?'):>3} µg/m³")

    # Particle counts
    c = [r.get(k, "?") for k in
         ("cnt_03um","cnt_05um","cnt_10um","cnt_25um","cnt_50um","cnt_100um")]
    lines.append(f"│  Counts  >0.3={c[0]:>5}  >0.5={c[1]:>5}  >1={c[2]:>5}"
                 f"  >2.5={c[3]:>4}  >5={c[4]:>3}  >10={c[5]:>3}")

    lines.append("└────────────────────────────────────────────┘")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description="Live ESP32 sensor monitor")
    parser.add_argument("--broker", default=BROKER)
    parser.add_argument("--topic",  default=TOPIC)
    args = parser.parse_args()

    print(f"Connecting to {args.broker}, topic: {args.topic}")
    print("Press Ctrl+C to quit.\n")

    def on_message(client, userdata, message):
        if message.topic.endswith("/status"):
            try:
                p = json.loads(message.payload.decode())
                print(f"[{time.strftime('%H:%M:%S')}] status → {p.get('status')}")
            except json.JSONDecodeError:
                pass
            return
        try:
            r = json.loads(message.payload.decode())
            print(fmt_reading(r))
        except json.JSONDecodeError:
            print(f"[{time.strftime('%H:%M:%S')}] non-JSON: {message.payload!r}")

    def on_connect(client, userdata, flags, reason_code, properties):
        if reason_code == 0:
            client.subscribe(args.topic + "/#")
            client.subscribe(args.topic + "/status")
            print(f"[{time.strftime('%H:%M:%S')}] Connected.\n")
        else:
            print(f"Connection refused: {reason_code}", file=sys.stderr)
            sys.exit(1)

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="esp32_monitor")
    client.on_connect = on_connect
    client.on_message = on_message

    signal.signal(signal.SIGINT, lambda s, f: (client.disconnect(), sys.exit(0)))

    client.connect(args.broker, 1883, keepalive=60)
    client.loop_forever()


if __name__ == "__main__":
    main()
