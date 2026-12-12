"""Connect as soon as the isolated Wokwi UART listener is ready."""
import socket,time
def connect():
    limit=time.monotonic()+25
    while True:
        try:return socket.create_connection(('127.0.0.1',49731),timeout=2)
        except OSError:
            if time.monotonic()>=limit:raise
            time.sleep(.04)
