/*
 * Sensor de Portao (Reed Switch ou Efeito Hall) + ESP32 + MQTT Discovery para Home Assistant
 * Serie Tutorial Maker II - Brincando com Ideias
 *
 * Sensor : Reed switch (NA) OU modulo digital de efeito Hall, no GPIO 27
 * Broker : Mosquitto no Home Assistant (homeassistant.local)
 *
 * Ligacao recomendada - Reed switch (sem resistor externo):
 *   GPIO27 ---- Reed switch ---- GND
 *   pinMode = INPUT_PULLUP -> contato fechado (portao fechado) = LOW
 *                              contato aberto  (portao aberto)  = HIGH
 *
 * Ligacao - Modulo de efeito Hall (ex: com LM393):
 *   VCC do modulo -> 3V3 do ESP32 (NAO use 5V! GPIO do ESP32 nao e tolerante a 5V)
 *   GND do modulo -> GND do ESP32
 *   OUT do modulo -> GPIO27
 *
 * Se o estado aparecer invertido no Home Assistant (ex: mostra "aberto" com o
 * portao fechado), basta trocar a constante NIVEL_ABERTO de HIGH para LOW.
 *
 * Bibliotecas necessarias:
 *   - PubSubClient  (Nick O'Leary)
 *   (sem ArduinoJson - payload simples "ON"/"OFF")
 */

#include <WiFi.h>
#include <PubSubClient.h>
#include "senhas.h"  //comentar essa linha: para definir as senhas do próprio sketch (descarta a necessidade do arquivo senhas.h)

// ---------------------------------------------
//  CONFIGURACOES
// ---------------------------------------------
//const char* WIFI_SSID     = "SEU_WIFI";
//const char* WIFI_PASSWORD = "SUA_SENHA_WIFI";

const char* MQTT_BROKER = "homeassistant.local";
const int MQTT_PORT = 1883;
//const char* MQTT_USER     = "SEU_USUARIO_MQTT";
//const char* MQTT_PASSWORD = "SUA_SENHA_MQTT";

const char* CLIENT_ID = "esp32-portao-garagem";
const char* TOPIC_STATE = "bki/portao_garagem/state";
const char* DISCOVERY_PORTAO = "homeassistant/binary_sensor/portao_garagem/config";

const int PINO_PORTAO = 27;
const bool NIVEL_ABERTO = LOW;           // (reed=LOW hall=HIGH) nivel digital que representa "portao aberto"
const unsigned long DEBOUNCE_MS = 200;   // filtra ruido mecanico do reed/hall
const long RECONECT_MS = 5000;

// ---------------------------------------------
//  OBJETOS GLOBAIS
// ---------------------------------------------
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

unsigned long lastReconect = 0;
bool ultimoEstadoPublicado = false;
bool forcarPublicacao = true;  // garante o 1o envio no boot e apos cada reconexao MQTT

// ---------------------------------------------
//  WIFI
// ---------------------------------------------
void verificarWifi() {
  if (WiFi.status() == WL_CONNECTED) return;

  unsigned long agora = millis();
  if (agora - lastReconect < RECONECT_MS) return;
  lastReconect = agora;

  Serial.println("WiFi desconectado! Reconectando...");
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(200);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi reconectado! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nFalhou. Tentara novamente.");
  }
}

// ---------------------------------------------
//  MQTT
// ---------------------------------------------
void verificarMQTT() {
  if (!mqtt.connected()) {
    unsigned long agora = millis();
    if (agora - lastReconect < RECONECT_MS) return;
    lastReconect = agora;

    Serial.print("Reconectando ao MQTT...");
    if (mqtt.connect(CLIENT_ID, MQTT_USER, MQTT_PASSWORD)) {
      Serial.println(" ok!");
      publicarDiscovery();
      forcarPublicacao = true;  // reenvia o estado atual apos reconectar
    } else {
      Serial.print(" falhou. rc=");
      Serial.println(mqtt.state());
    }
  }
}

// ---------------------------------------------
//  MQTT DISCOVERY
// ---------------------------------------------
void publicarDiscovery() {
  mqtt.setBufferSize(512);

  String payload = R"({
    "name": "Portão Garagem",
    "state_topic": "bki/portao_garagem/state",
    "device_class": "garage_door",
    "payload_on": "ON",
    "payload_off": "OFF",
    "unique_id": "portao_garagem_estado",
    "suggested_area": "Garagem"
  })";
  mqtt.publish(DISCOVERY_PORTAO, payload.c_str(), true);

  Serial.println("MQTT Discovery publicado!");
}

// ---------------------------------------------
//  LEITURA COM DEBOUNCE (nao-bloqueante)
// ---------------------------------------------
bool lerPortaoDebounced() {
  static bool estadoFiltrado = HIGH;
  static bool ultimaLeitura = HIGH;
  static unsigned long ultimaMudanca = 0;

  bool leituraAtual = digitalRead(PINO_PORTAO);

  if (leituraAtual != ultimaLeitura) {
    ultimaMudanca = millis();
    ultimaLeitura = leituraAtual;
  }

  if ((millis() - ultimaMudanca) > DEBOUNCE_MS) {
    estadoFiltrado = leituraAtual;
  }

  return estadoFiltrado;
}

// ---------------------------------------------
//  PUBLICAR ESTADO - sem ArduinoJson
// ---------------------------------------------
void publicarEstado(bool aberto) {
  const char* payload = aberto ? "ON" : "OFF";

  // retain = true: o Home Assistant sempre sabe o ultimo estado conhecido,
  // mesmo apos reiniciar o broker ou o proprio Home Assistant
  if (mqtt.publish(TOPIC_STATE, payload, true))
    Serial.printf("[PORTAO] Estado mudou -> %s | OK\n", payload);
  else
    Serial.println("[MQTT] Falha ao publicar.");
}

// ---------------------------------------------
//  SETUP
// ---------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PINO_PORTAO, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("=== Sensor de Portao (Reed/Hall) + MQTT Discovery - Brincando com Ideias ===");
  Serial.print("Conectando ao WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nConectado! IP: " + WiFi.localIP().toString());

  mqtt.setServer(MQTT_BROKER, MQTT_PORT);

  if (mqtt.connect(CLIENT_ID, MQTT_USER, MQTT_PASSWORD)) {
    publicarDiscovery();
    Serial.println("[MQTT] Conectado e discovery publicado!");
  }
}

// ---------------------------------------------
//  LOOP
// ---------------------------------------------
void loop() {
  verificarWifi();

  if (WiFi.status() == WL_CONNECTED) {
    verificarMQTT();
    mqtt.loop();
  }

  if (WiFi.status() == WL_CONNECTED && mqtt.connected()) {
    bool estadoFiltrado = lerPortaoDebounced();
    bool aberto = (estadoFiltrado == NIVEL_ABERTO);

    if (aberto != ultimoEstadoPublicado || forcarPublicacao) {
      publicarEstado(aberto);
      ultimoEstadoPublicado = aberto;
      forcarPublicacao = false;
    }
  }
}
