import socket

ESP32_IP   = "192.168.4.1"
ESP32_PORT = 5005

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

print("Commands: + (brighter)  - (dimmer)  q (quit)")

while True:
    cmd = input("> ").strip()

    if cmd == 'q':
        break
    elif cmd in ('+', '-'):
        sock.sendto(cmd.encode(), (ESP32_IP, ESP32_PORT))
        print(f"Sent: {cmd}")
    else:
        print("Use + or -")

sock.close()