// esp32_sense.ino
#include <WiFi.h>
#include <ArduinoJson.h>
#include "HCSR04.h" // Se asume una librería para el sensor

// --- CONFIGURACIÓN DE RED ---
const char* ssid = "Gabriel";
const char* password = "1234567890";
const char* server_ip = "192.168.130.235"; // IP DEL PC DONDE CORRE EL SERVIDOR
const uint16_t server_port = 10000;

// --- CONFIGURACIÓN DE PINES Y SENSOR ---
const int TRIGGER_PIN = 4;
const int ECHO_PIN = 2;
UltraSonicDistanceSensor distanceSensor(TRIGGER_PIN, ECHO_PIN);

// --- VARIABLES DE ESTADO ---
WiFiClient client;
unsigned long last_reading_time = 0;
unsigned long last_ping_time = 0;
const long READING_INTERVAL = 50; // Muestreo cada 50 ms
const long PING_INTERVAL = 10000; // Ping cada 10 segundos

void setup() {
    Serial.begin(115200);
    connectToWiFi();
}

void loop() {
    if (!client.connected()) {
        connectToServer();
    } else {
        // Tarea 1: Leer el sensor a intervalos regulares (no bloqueante)
        if (millis() - last_reading_time > READING_INTERVAL) {
            float distance = distanceSensor.measureDistanceCm();
            if (distance > 0) { // Enviar solo si la lectura es válida
                sendDistance(distance);
            }
            last_reading_time = millis();
        }

        // Tarea 2: Enviar PING para mantener la conexión viva (no bloqueante)
        if (millis() - last_ping_time > PING_INTERVAL) {
             sendPing();
             last_ping_time = millis();
        }
    }
}

void sendDistance(float dist) {
    StaticJsonDocument<100> doc;
    doc["distance"] = dist;

    serializeJson(doc, client);
    client.println(); // Envía el terminador de línea '\n'
    Serial.printf("Enviada distancia: %.2f cm\n", dist);
}

void sendPing() {
    StaticJsonDocument<50> doc;
    doc["type"] = "ping";
    serializeJson(doc, client);
    client.println();
}

void registerWithServer() {
    StaticJsonDocument<50> doc;
    doc["register"] = "sense";
    serializeJson(doc, client);
    client.println();
    Serial.println("Registrado con el servidor como SENSE.");
}

void connectToServer() {
    Serial.println("Intentando conectar al servidor...");
    if (client.connect(server_ip, server_port)) {
        Serial.println("Conectado al servidor!");
        registerWithServer();
        last_ping_time = millis(); // Reiniciar timer de ping
    } else {
        Serial.println("Conexión fallida. Reintentando en 5 segundos...");
        delay(5000);
    }
}

void connectToWiFi() {
    Serial.print("Conectando a WiFi...");
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("\nConectado a la red WiFi!");
}