#!/usr/bin/env python3
"""Console local para o mesmo protocolo JSON Lines usado pelo supervisório web.

Uso: python3 tools/serial_lab.py /dev/ttyACM0 --log experimentos-locais/ensaio.jsonl
Digite STATUS ou JSON como {"cmd":"DESIGN_LR","args":{"overshoot_pct":10,"settling_s":1.2}}.
O programa não inicia motor automaticamente. Somente um cliente deve abrir a porta por vez.
"""
import argparse
import json
import sys
import threading
import time
from datetime import datetime, timezone
from pathlib import Path

try:
    import serial
except ImportError as exc:
    raise SystemExit("Instale pyserial: python3 -m pip install pyserial") from exc


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="porta USB CDC, por exemplo /dev/ttyACM0")
    parser.add_argument("--log", type=Path, required=True, help="arquivo JSONL local dos comandos e respostas")
    args = parser.parse_args()
    args.log.parent.mkdir(parents=True, exist_ok=True)
    next_id = 1
    running = threading.Event()
    running.set()
    lock = threading.Lock()

    try:
        device = serial.Serial(args.port, 115200, timeout=0.25, write_timeout=2)
    except serial.SerialException as exc:
        raise SystemExit(f"Não foi possível abrir a porta: {exc}") from exc

    with device, args.log.open("a", encoding="utf-8") as log:
        def write_log(direction: str, payload: object) -> None:
            entry = {"at": datetime.now(timezone.utc).isoformat(), "direction": direction, "payload": payload}
            with lock:
                log.write(json.dumps(entry, ensure_ascii=False) + "\n")
                log.flush()

        def receive() -> None:
            while running.is_set():
                try:
                    line = device.readline()
                except serial.SerialException as exc:
                    print(f"Falha serial: {exc}", file=sys.stderr)
                    running.clear()
                    return
                if not line:
                    continue
                try:
                    frame = json.loads(line.decode("utf-8"))
                    if not isinstance(frame, dict) or frame.get("v") != 1:
                        raise ValueError("versão ou estrutura inválida")
                except (UnicodeError, json.JSONDecodeError, ValueError) as exc:
                    write_log("invalid", {"error": str(exc), "raw": line.decode("utf-8", errors="replace")})
                    continue
                write_log("rx", frame)
                if frame.get("type") != "TELEMETRY":
                    print(json.dumps(frame, ensure_ascii=False), flush=True)

        thread = threading.Thread(target=receive, daemon=True)
        thread.start()
        print("Porta aberta. Digite comandos; Ctrl+C encerra. Heartbeat automático ativo.")
        last_heartbeat = 0.0
        try:
            while running.is_set():
                if time.monotonic() - last_heartbeat >= 1.0:
                    frame = {"v": 1, "id": next_id, "cmd": "HEARTBEAT"}
                    next_id += 1
                    device.write((json.dumps(frame) + "\n").encode())
                    write_log("tx", frame)
                    last_heartbeat = time.monotonic()
                import select
                ready, _, _ = select.select([sys.stdin], [], [], 0.2)
                if not ready:
                    continue
                line = sys.stdin.readline()
                if not line:
                    break
                try:
                    user = json.loads(line) if line.lstrip().startswith("{") else {"cmd": line.strip()}
                    if not isinstance(user, dict) or not isinstance(user.get("cmd"), str) or not user["cmd"]:
                        raise ValueError("Informe cmd como string.")
                    frame = {"v": 1, "id": next_id, "cmd": user["cmd"]}
                    if "args" in user:
                        if not isinstance(user["args"], dict):
                            raise ValueError("args deve ser objeto JSON.")
                        frame["args"] = user["args"]
                    next_id += 1
                    device.write((json.dumps(frame, separators=(",", ":")) + "\n").encode())
                    write_log("tx", frame)
                except (ValueError, json.JSONDecodeError, serial.SerialException) as exc:
                    print(f"Comando não enviado: {exc}", file=sys.stderr)
        except KeyboardInterrupt:
            pass
        finally:
            running.clear()
            try:
                frame = {"v": 1, "id": next_id, "cmd": "STOP"}
                device.write((json.dumps(frame) + "\n").encode())
                write_log("tx", frame)
            except serial.SerialException:
                pass
            thread.join(timeout=1)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
