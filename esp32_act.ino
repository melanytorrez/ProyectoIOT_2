// esp32_act.ino
#include <WiFi.h>
#include <ArduinoJson.h>

// --- CONFIGURACIÓN DE RED ---
const char* ssid = "UCB-PREMIUM";
const char* password = "lacatoucb";
const char* server_ip = "192.168.91.135"; // IP DEL PC DONDE CORRE EL SERVIDOR
const uint16_t server_port = 10000;

// --- CONFIGURACIÓN DE PINES ---
const int LED_RED_PIN = 23;
const int LED_ORANGE_PIN = 22;
const int LED_GREEN_PIN = 21;
const int BUZZER_PIN = 19;

// --- VARIABLES DE ESTADO Y TIMERS (NO BLOQUEANTE) ---
WiFiClient client;
enum SystemState { STATE_IDLE, ZONE_RED, ZONE_ORANGE, ZONE_GREEN };
SystemState currentState = STATE_IDLE;

unsigned long last_led_toggle_time = 0;
unsigned long last_buzzer_toggle_time = 0;
unsigned long last_ping_time = 0;
const long PING_INTERVAL = 10000;

void setup() {
    Serial.begin(115200);
    pinMode(LED_RED_PIN, OUTPUT);
    pinMode(LED_ORANGE_PIN, OUTPUT);
    pinMode(LED_GREEN_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    
    connectToWiFi();
}

void loop() {
    if (!client.connected()) {
        connectToServer();
    } else {
        // Tarea 1: Escuchar comandos del servidor
        if (client.available()) {
            String line = client.readStringUntil('\n');
            handleCommand(line);
        }

        // Tarea 2: Actualizar estado de actuadores (lógica no bloqueante)
        updateActuators();
        
        // Tarea 3: Enviar PING para mantener la conexión
        if (millis() - last_ping_time > PING_INTERVAL) {
             sendPing();
             last_ping_time = millis();
        }
    }
}

void handleCommand(String command) {
    StaticJsonDocument<200> doc;
    DeserializationError error = deserializeJson(doc, command);

    if (error) {
        Serial.print("Error al parsear JSON: ");
        Serial.println(error.c_str());
        return;
    }

    if (doc.containsKey("set_state")) {
        String newState = doc["set_state"];
        Serial.print("Recibido nuevo estado: ");
        Serial.println(newState);

        if (newState == "ZONE_RED") currentState = ZONE_RED;
        else if (newState == "ZONE_ORANGE") currentState = ZONE_ORANGE;
        else if (newState == "ZONE_GREEN") currentState = ZONE_GREEN;
        else currentState = STATE_IDLE;
        
        // Al cambiar de estado, resetear actuadores inmediatamente
        resetActuators();
    }
}

void updateActuators() {
    // Esta función es llamada en cada loop. Es el corazón de la lógica no bloqueante.
    switch (currentState) {
        case ZONE_RED:
            // LED rojo parpadea a 5Hz (periodo 100ms)
            if (millis() - last_led_toggle_time > 100) {
                digitalWrite(LED_RED_PIN, !digitalRead(LED_RED_PIN));
                last_led_toggle_time = millis();
            }
            // Buzzer a 10Hz (periodo 50ms)
            if (millis() - last_buzzer_toggle_time > 50) {
                digitalWrite(BUZZER_PIN, !digitalRead(BUZZER_PIN));
                last_buzzer_toggle_time = millis();
            }
            break;
        case ZONE_ORANGE:
            // LED naranja a 5Hz (periodo 100ms)
             if (millis() - last_led_toggle_time > 100) {
                digitalWrite(LED_ORANGE_PIN, !digitalRead(LED_ORANGE_PIN));
                last_led_toggle_time = millis();
            }
            // Buzzer a 4Hz (periodo 125ms)
            if (millis() - last_buzzer_toggle_time > 125) {
                digitalWrite(BUZZER_PIN, !digitalRead(BUZZER_PIN));
                last_buzzer_toggle_time = millis();
            }
            break;
        case ZONE_GREEN:
            digitalWrite(LED_GREEN_PIN, HIGH); // LED verde fijo
            // Buzzer a 1Hz (periodo 500ms)
            if (millis() - last_buzzer_toggle_time > 500) {
                digitalWrite(BUZZER_PIN, !digitalRead(BUZZER_PIN));
                last_buzzer_toggle_time = millis();
            }
            break;
        case STATE_IDLE:
        default:
            // Todo apagado. La función resetActuators ya se encarga de esto.
            break;
    }
}

void resetActuators() {
    digitalWrite(LED_RED_PIN, LOW);
    digitalWrite(LED_ORANGE_PIN, LOW);
    digitalWrite(LED_GREEN_PIN, LOW);
    digitalWrite(BUZZER_PIN, LOW);
}

// Funciones de conexión (connectToWiFi, connectToServer, register, ping)

void sendPing() {
  StaticJsonDocument<50> doc;
  doc["type"] = "ping";
  serializeJson(doc, client);
  client.println();
}

void registerWithServer() {
  StaticJsonDocument<50> doc;
  doc["register"] = "act";
  serializeJson(doc, client);
  client.println();
  Serial.println("Registrado con el servidor como ACT.");
}

void connectToServer() {
  Serial.println("Intentando conectar al servidor...");
  if (client.connect(server_ip, server_port)) {
    Serial.println("Conectado al servidor!");
    registerWithServer();
    last_ping_time = millis();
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
