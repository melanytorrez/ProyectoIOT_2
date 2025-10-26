# servidor_tcp.py

import socket
import threading
import json
import time
from datetime import datetime 

# --- CONFIGURACIÓN ---
HOST = '0.0.0.0'  # Escuchar en todas las interfaces
PORT = 10000
HYSTERESIS_CM = 5.0  # Histéresis de +/- 5 cm
THRESHOLDS = {
    'RED_UPPER': 50.0,
    'ORANGE_UPPER': 100.0
}

class TCPServer:
    """
    Clase principal del servidor. Gestiona las conexiones de los clientes
    y mantiene el estado global del sistema de advertencia.
    Implementa la lógica de zonas con histéresis.
    """
    def __init__(self, host, port):
        self.host = host
        self.port = port
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        
        # Almacenes para los clientes (sockets)
        self.sense_client = None
        self.act_client = None
        
        # Estado del sistema
        self.current_zone = "IDLE" # Puede ser IDLE, GREEN, ORANGE, RED
        self.last_distance = -1.0
        
        # Objeto Lock para garantizar la seguridad en el acceso a recursos compartidos
        # desde múltiples hilos (thread-safety).
        self.lock = threading.Lock()
        print("[SERVER] Servidor inicializado.")

    def start(self):
        """Inicia el servidor para que escuche conexiones entrantes."""
        self.sock.bind((self.host, self.port))
        self.sock.listen(5)
        print(f"[*] Servidor escuchando en {self.host}:{self.port}")

        try:
            while True:
                client_socket, addr = self.sock.accept()
                # Inicia un nuevo hilo para manejar al cliente
                handler_thread = ClientHandler(client_socket, addr, self)
                handler_thread.start()
        except KeyboardInterrupt:
            print("\n[SERVER] Deteniendo servidor...")
        finally:
            self.sock.close()
            print("[SERVER] Servidor cerrado.")

    def register_client(self, client_type, client_socket):
        """Registra un cliente como 'sense' o 'act' de forma segura."""
        with self.lock:
            if client_type == 'sense':
                self.sense_client = client_socket
                print(f"[REGISTRO] Cliente {client_socket.getpeername()} registrado como SENSE.")
            elif client_type == 'act':
                self.act_client = client_socket
                print(f"[REGISTRO] Cliente {client_socket.getpeername()} registrado como ACT.")
                # Al registrar un nuevo actuador, enviarle el estado actual
                self._send_state_to_actuator(self.current_zone)

    def unregister_client(self, client_socket):
        """Elimina el registro de un cliente al desconectarse."""
        with self.lock:
            if self.sense_client == client_socket:
                self.sense_client = None
                print(f"[DESCONEXION] Cliente SENSE desconectado.")
            elif self.act_client == client_socket:
                self.act_client = None
                print(f"[DESCONEXION] Cliente ACT desconectado.")

    def update_system_state(self, distance):
        """
        Lógica central. Determina la zona actual basándose en la distancia
        y la histéresis, y notifica al actuador si hay un cambio.
        """
        new_zone = self.current_zone
        
        # Aplicar lógica de histéresis
        if self.current_zone == "GREEN":
            if distance < THRESHOLDS['ORANGE_UPPER'] - HYSTERESIS_CM:
                new_zone = "ORANGE"
        elif self.current_zone == "ORANGE":
            if distance >= THRESHOLDS['ORANGE_UPPER'] + HYSTERESIS_CM:
                new_zone = "GREEN"
            elif distance < THRESHOLDS['RED_UPPER'] - HYSTERESIS_CM:
                new_zone = "RED"
        elif self.current_zone == "RED":
            if distance >= THRESHOLDS['RED_UPPER'] + HYSTERESIS_CM:
                new_zone = "ORANGE"
        else: # Estado inicial o IDLE
            if distance < THRESHOLDS['RED_UPPER']:
                new_zone = "RED"
            elif distance < THRESHOLDS['ORANGE_UPPER']:
                new_zone = "ORANGE"
            else:
                new_zone = "GREEN"

        with self.lock:
            self.last_distance = distance
            if new_zone != self.current_zone:
                self.current_zone = new_zone
                print(f"[LOGICA] Cambio de estado! Distancia: {distance:.2f} cm -> Nueva zona: {self.current_zone}")
                self._send_state_to_actuator(self.current_zone)

    def _send_state_to_actuator(self, zone_name):
        """Envía un comando de estado al cliente actuador si está conectado."""
        if self.act_client:
            message = {"set_state": f"ZONE_{zone_name}"}
            try:
                self.act_client.sendall((json.dumps(message) + '\n').encode('utf-8'))
                timestamp = datetime.now().strftime('%H:%M:%S.%f')[:-3]
                print(f"[{timestamp}] [COMANDO ENVIADO] A ACT: {message}")
            except (socket.error, BrokenPipeError) as e:
                print(f"[ERROR ENVIO] No se pudo enviar a ACT: {e}")
        else:
            print("[ADVERTENCIA] No hay cliente ACT conectado para recibir el comando.")

class ClientHandler(threading.Thread):
    """
    Clase que maneja la comunicación con un único cliente en un hilo separado.
    """
    def __init__(self, sock, addr, server_instance):
        super().__init__()
        self.sock = sock
        self.addr = addr
        self.server = server_instance
        self.client_type = "UNKNOWN"
        print(f"[CONEXION] Nueva conexión de {self.addr}")

    def run(self):
        """Bucle principal de escucha para el cliente."""
        buffer = ""
        try:
            while True:
                data = self.sock.recv(1024)
                if not data:
                    break # Cliente desconectado limpiamente
                
                buffer += data.decode('utf-8')
                
                # Procesar mensajes completos (terminados en '\n')
                while '\n' in buffer:
                    message_str, buffer = buffer.split('\n', 1)
                    self._handle_message(message_str)

        except ConnectionResetError:
            print(f"[ERROR] Conexión reiniciada por {self.addr}")
        except Exception as e:
            print(f"[ERROR INESPERADO] {self.addr}: {e}")
        finally:
            self.server.unregister_client(self.sock)
            self.sock.close()
            print(f"[FIN HILO] Hilo para {self.addr} terminado.")

    def _handle_message(self, message_str):
        """Parsea y procesa un único mensaje JSON."""
        try:
            message = json.loads(message_str)
            timestamp = datetime.now().strftime('%H:%M:%S.%f')[:-3]
            print(f"[{timestamp}] [RECIBIDO] de {self.addr}: {message}")

            if 'register' in message:
                self.client_type = message['register'].lower()
                self.server.register_client(self.client_type, self.sock)
            
            elif 'distance' in message:
                if self.client_type == 'sense':
                    self.server.update_system_state(float(message['distance']))
                else:
                    print(f"[ADVERTENCIA] Mensaje 'distance' de un cliente no registrado como SENSE.")
            
            elif 'type' in message and message['type'] == 'ping':
                # El PING se usa para mantener la conexión viva, solo lo registramos.
                pass # print(f"[PING] de {self.addr}") # Descomentar para depuración

            else:
                print(f"[ADVERTENCIA] Mensaje con formato desconocido de {self.addr}: {message}")

        except json.JSONDecodeError:
            print(f"[ERROR JSON] Mensaje mal formado de {self.addr}: '{message_str}'")
        except (ValueError, TypeError) as e:
            print(f"[ERROR DATO] Error en el valor del mensaje de {self.addr}: {e}")


if __name__ == "__main__":
    server = TCPServer(HOST, PORT)
    server.start()