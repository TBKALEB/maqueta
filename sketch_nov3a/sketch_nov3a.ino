#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Servo.h>
#include <DNSServer.h>
#include <EEPROM.h>

// ======= CONFIGURACIÓN EEPROM y WIFI =======
#define EEPROM_SIZE 96
#define CONFIG_BUTTON_PRESS_TIME 5000  // 5 segundos para borrar credenciales

char saved_ssid[32];
char saved_password[64];

const byte DNS_PORT = 53;
DNSServer dnsServer;

enum ModoOperacion {
  NORMAL,
  CONFIGURACION,
  SIN_RED
};
ModoOperacion modoActual = SIN_RED;

// ======= SERVOS =======
Servo servo1, servo2, servo3, servo4;

// ======= PINES =======
// Servos
const int servo1Pin = D1;
const int servo2Pin = D2;
const int servo3Pin = D5;
const int servo4Pin = D6;

// LEDs amarillos
const int ledServo1 = D0;
const int ledServo2 = D3;
const int ledServo3 = D7;
const int ledServo4 = D8;

// Botón general
const int buttonPin = D4;

// ======= VARIABLES =======
bool lastButtonState = HIGH;
unsigned long buttonPressTime = 0;

int posCerrado = 180;
int posAbierto = 0;

int posActual1 = posCerrado;
int posActual2 = posCerrado;
int posActual3 = posCerrado;
int posActual4 = posCerrado;

ESP8266WebServer server(80);

// ======= FUNCIONES EEPROM =======
void cargarCredenciales() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, saved_ssid);
  EEPROM.get(32, saved_password);
  saved_ssid[31] = '\0';
  saved_password[63] = '\0';
  if (saved_ssid[0] < 32 || saved_ssid[0] > 126) saved_ssid[0] = '\0';
  EEPROM.end();
}

void guardarCredenciales() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.put(0, saved_ssid);
  EEPROM.put(32, saved_password);
  EEPROM.commit();
  EEPROM.end();
}

void borrarCredenciales() {
  Serial.println("🧹 Borrando credenciales WiFi...");
  EEPROM.begin(EEPROM_SIZE);
  for (int i = 0; i < EEPROM_SIZE; i++) EEPROM.write(i, 0);
  EEPROM.commit();
  EEPROM.end();
  delay(1000);
  iniciarModoConfiguracion();
}

// ======= WIFI =======
bool intentarConectar() {
  Serial.print("Intentando conectar a: ");
  Serial.println(saved_ssid);
  WiFi.mode(WIFI_STA);
  WiFi.begin(saved_ssid, saved_password);
  for (int i = 0; i < 30; i++) {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n✅ WiFi conectado!");
      Serial.print("IP: ");
      Serial.println(WiFi.localIP());
      return true;
    }
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n❌ Falló la conexión WiFi.");
  WiFi.disconnect();
  return false;
}

// ======= PORTAL CONFIG =======
void handleConfigSave() {
  String newSsid = server.arg("ssid");
  String newPass = server.arg("password");
  if (newSsid.length() < 5) {
    server.send(400, "text/html", "<h1>❌ Error</h1><p>SSID demasiado corto.</p><p><a href='/'>Volver</a></p>");
    return;
  }
  newSsid.toCharArray(saved_ssid, sizeof(saved_ssid));
  newPass.toCharArray(saved_password, sizeof(saved_password));
  guardarCredenciales();
  server.send(200, "text/html", "<h1>✅ Guardado!</h1><p>Reiniciando...</p>");
  delay(1000);
  ESP.reset();
}

void handleConfigRoot() {
  String html = R"rawliteral(
    <!DOCTYPE html>
    <html><body>
    <h2>🚪 Configuración Domótica</h2>
    <form method='get' action='guardar'>
    <label>SSID:</label><br><input name='ssid'><br>
    <label>Password:</label><br><input name='password'><br><br>
    <input type='submit' value='Guardar'>
    </form></body></html>
  )rawliteral";
  server.send(200, "text/html", html);
}

void iniciarModoConfiguracion() {
  modoActual = CONFIGURACION;
  Serial.println("🌐 Modo configuración activado...");
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("DOOR_SETUP_AP", "");
  dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());
  server.on("/", handleConfigRoot);
  server.on("/guardar", handleConfigSave);
  server.begin();
}

// ======= CONTROL DE SERVOS =======
void moverServoYLed(Servo &servo, int &posActual, const int ledPin) {
  posActual = (posActual == posCerrado) ? posAbierto : posCerrado;
  servo.write(posActual);
  digitalWrite(ledPin, posActual == posAbierto ? HIGH : LOW);
}

void cerrarTodo() {
  servo1.write(posCerrado);
  servo2.write(posCerrado);
  servo3.write(posCerrado);
  servo4.write(posCerrado);
  digitalWrite(ledServo1, LOW);
  digitalWrite(ledServo2, LOW);
  digitalWrite(ledServo3, LOW);
  digitalWrite(ledServo4, LOW);
  posActual1 = posCerrado;
  posActual2 = posCerrado;
  posActual3 = posCerrado;
  posActual4 = posCerrado;
  Serial.println("🔒 Todo cerrado.");
}

void toggleServo(int servoNumero) {
  switch (servoNumero) {
    case 1: moverServoYLed(servo1, posActual1, ledServo1); break;
    case 2: moverServoYLed(servo2, posActual2, ledServo2); break;
    case 3: moverServoYLed(servo3, posActual3, ledServo3); break;
    case 4: moverServoYLed(servo4, posActual4, ledServo4); break;
    case 0:
      moverServoYLed(servo1, posActual1, ledServo1);
      moverServoYLed(servo2, posActual2, ledServo2);
      moverServoYLed(servo3, posActual3, ledServo3);
      moverServoYLed(servo4, posActual4, ledServo4);
      break;
  }
}

// ======= SETUP =======
void setup() {
  Serial.begin(115200);

  servo1.attach(servo1Pin);
  servo2.attach(servo2Pin);
  servo3.attach(servo3Pin);
  servo4.attach(servo4Pin);

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledServo1, OUTPUT);
  pinMode(ledServo2, OUTPUT);
  pinMode(ledServo3, OUTPUT);
  pinMode(ledServo4, OUTPUT);

  // Cerrar todo al iniciar
  cerrarTodo();

  cargarCredenciales();

  if (saved_ssid[0] != '\0' && strlen(saved_ssid) > 4) {
    if (intentarConectar()) {
      modoActual = NORMAL;
      server.on("/activar", HTTP_GET, []() {
        int servoParam = server.arg("servo").toInt();
        toggleServo(servoParam);
        server.send(200, "text/plain", "Servo activado");
      });
      server.begin();
    } else {
      modoActual = SIN_RED;
    }
  } else {
    iniciarModoConfiguracion();
  }
}

// ======= LOOP =======
void loop() {
  if (modoActual == NORMAL) {
    server.handleClient();
  } else if (modoActual == CONFIGURACION) {
    dnsServer.processNextRequest();
    server.handleClient();
  }

  bool reading = digitalRead(buttonPin);

  if (reading == LOW && lastButtonState == HIGH) {
    buttonPressTime = millis();
  }

  // Pulsación larga = borrar WiFi
  if (reading == LOW && (millis() - buttonPressTime > CONFIG_BUTTON_PRESS_TIME)) {
    borrarCredenciales();
  }

  // Pulsación corta = abrir/cerrar todo
  if (reading == HIGH && lastButtonState == LOW && (millis() - buttonPressTime < CONFIG_BUTTON_PRESS_TIME)) {
    toggleServo(0);
  }

  lastButtonState = reading;
}
