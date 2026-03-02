#!/usr/bin/env python3
"""
simulate_device.py — Stand-in for the ESP32 sensor device.

Publishes sensor readings and a status message to the MQTT broker so Stage 3
device tests can run without physical hardware.  Also used by the meta-test
to confirm that tests correctly catch out-of-range values.

Modes (--mode):
  good       All values within plausible ranges           → all tests PASS
  bad-co2    CO2 = 9999 ppm  (> 1500 limit)              → test_co2_plausible FAIL
  bad-temp   Temperature = 55.0 °C  (> 40 limit)         → test_temperature_plausible FAIL
  bad-aqi    ENS160 AQI = 0  (< 1 limit)                 → test_ens160_aqi_range FAIL
  bad-keys   co2_scd key omitted from payload             → test_required_keys_present FAIL

Usage:
  python3 simulate_device.py                              # good mode, runs until Ctrl+C
  python3 simulate_device.py --mode bad-co2              # inject bad CO2
  python3 simulate_device.py --broker localhost --port 1884 --count 10
"""

import argparse
import json
import signal
import sys
import time

import paho.mqtt.client as mqtt

BROKER  = "192.168.1.161"
PORT    = 1883
TOPIC   = "esp32/env_sensor/living_room"
CADENCE = 5.0


def make_reading(mode: str) -> dict:
    """Return a sensor reading dict for the given mode."""
    base = {
        "aqi_ens": 2,
        "tvoc":    120,
        "eco2":    800,
        "co2_scd": 900,
        "temp":    22.5,
        "rh":      45.0,
        "temp_src": "SIM",
        "pm1":     3,
        "pm25":    6,
        "pm10":    10,
        "aqi_pms": 25,
        "hcho":    2,
        "cnt_03um": 800,
        "cnt_05um": 400,
        "cnt_10um": 150,
        "cnt_25um": 40,
        "cnt_50um": 8,
        "cnt_100um": 1,
    }

    if mode == "bad-co2":
        base["co2_scd"] = 9999          # above 1500 ppm limit
    elif mode == "bad-temp":
        base["temp"] = 55.0             # above 40 °C limit
    elif mode == "bad-aqi":
        base["aqi_ens"] = 0             # below 1 limit (ENS160 range is 1–5)
    elif mode == "bad-keys":
        del base["co2_scd"]             # required key missing

    return base


def main():
    parser = argparse.ArgumentParser(description="ESP32 device simulator for MQTT tests")
    parser.add_argument("--broker",  default=BROKER,  help="MQTT broker host")
    parser.add_argument("--port",    default=PORT,    type=int, help="MQTT broker port")
    parser.add_argument("--topic",   default=TOPIC,   help="Base MQTT topic (data)")
    parser.add_argument("--cadence", default=CADENCE, type=float,
                        help="Publish interval in seconds")
    parser.add_argument("--count",   default=0,       type=int,
                        help="Number of readings to publish then exit (0 = run forever)")
    parser.add_argument("--mode",    default="good",
                        choices=["good", "bad-co2", "bad-temp", "bad-aqi", "bad-keys"],
                        help="Simulation mode (see module docstring)")
    args = parser.parse_args()

    status_topic = args.topic + "/status"

    def on_connect(client, userdata, flags, reason_code, properties):
        if reason_code != 0:
            print(f"[sim] connection refused: {reason_code}", file=sys.stderr)
            sys.exit(1)
        # Publish retained status message — mirrors what the real device does on boot.
        client.publish(status_topic, json.dumps({"status": "online"}), qos=1, retain=True)
        print(f"[sim] connected → published status=online (retain) to {status_topic}")

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,
                         client_id=f"device_sim_{args.mode}")
    client.on_connect = on_connect

    signal.signal(signal.SIGTERM, lambda s, f: (client.disconnect(), sys.exit(0)))

    print(f"[sim] connecting to {args.broker}:{args.port}  topic={args.topic}  "
          f"mode={args.mode}  cadence={args.cadence}s")
    client.connect(args.broker, args.port, keepalive=60)
    client.loop_start()

    # Wait for the on_connect callback to fire before publishing readings.
    time.sleep(1.0)

    n = 0
    try:
        while True:
            reading = make_reading(args.mode)
            payload = json.dumps(reading)
            client.publish(args.topic, payload, qos=1)
            n += 1
            print(f"[sim] published reading #{n}  mode={args.mode}  "
                  f"co2={reading.get('co2_scd', 'MISSING')}  "
                  f"temp={reading.get('temp', '?')}  "
                  f"aqi_ens={reading.get('aqi_ens', '?')}")
            if args.count and n >= args.count:
                break
            time.sleep(args.cadence)
    except KeyboardInterrupt:
        pass

    client.disconnect()
    print(f"[sim] done — published {n} reading(s)")


if __name__ == "__main__":
    main()
