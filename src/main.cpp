#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <Servo.h>
#include <PubSubClient.h>

// ------------------- CONFIGURACIÓN WIFI Y MQTT -------------------
const char* ssid = "tangamandapio"; //Nombre de la red WiFi
const char* password = "pxndx123"; //Contraseña de la red Wifi
// Servidor MQTT público.
const char* mqtt_server = "broker.mqtt-dashboard.com";

// --- Clientes WiFi y MQTT ---
WiFiClient espClient; 
PubSubClient client(espClient);

// --- Topics MQTT ---
// Topic para publicar el valor del potenciómetro (sensor)
const char* topic_sensor = "juan/sensor";
// Topic para publicar el ángulo actual del servo (actuador)
const char* topic_servo_estado = "juan/servo_estado";
// Topic al que nos suscribimos para recibir comandos para el servo
const char* topic_servo_comando = "juan/servo";


// ------------------- PINES Y VARIABLES GLOBALES -------------------
const int potPin = A0;    // Pin analógico para el potenciómetro
const int servoPin = D6;  // Pin digital para el servo

Servo miServo;            // Objeto para controlar el servo
int valorPot = 0;         // Guarda el valor leído del potenciómetro (0-1024)
int anguloServo = 0;      // Guarda el ángulo actual del servo (0-180)

// --- Control de tiempo para publicaciones MQTT (no bloqueante) ---
unsigned long ultimoEnvio = 0;
const unsigned long intervalo = 0; // Publicar cada 0 segundos


// ------------------- DECLARACIÓN DE FUNCIONES -------------------
void setup_wifi();
void callback(char* topic, byte* payload, unsigned int length);
void reconnect();


// ------------------- CONFIGURACIÓN INICIAL (SETUP) -------------------
void setup() {
  Serial.begin(115200);

  // --- Configurar el servo ---
  miServo.attach(servoPin); // Asigna el pin al objeto servo
  miServo.write(0);         // Posición inicial del servo
  anguloServo = 0;

  // --- Conexión a WiFi y MQTT ---
  setup_wifi(); // Llama a la función que conecta a la red WiFi
  client.setServer(mqtt_server, 1883); // Configura el servidor MQTT y el puerto
  client.setCallback(callback); // Asigna la función que se ejecutará al recibir un mensaje
}


// ------------------- BUCLE PRINCIPAL (LOOP) -------------------
void loop() {
  // Si no estamos conectados al broker MQTT, intenta reconectar
  if (!client.connected()) {
    reconnect();
  }
  // Permite que el cliente MQTT procese mensajes entrantes y mantenga la conexión
  client.loop();

  // --- Lectura del potenciómetro y control local del servo ---
  valorPot = analogRead(potPin);
  anguloServo = map(valorPot, 0, 1023, 0, 180);
  miServo.write(anguloServo);

  // --- Publicación de datos por MQTT cada `intervalo` de tiempo ---
  unsigned long ahora = millis();
  if (ahora - ultimoEnvio >= intervalo) {
    ultimoEnvio = ahora; // Actualiza el tiempo del último envío

    // Publica el valor del potenciómetro
    client.publish(topic_sensor, String(valorPot).c_str(), true);
    
    // Publica el ángulo actual del servo
    client.publish(topic_servo_estado, String(anguloServo).c_str(), true);

    Serial.println("Valores publicados en MQTT.");
  }
  
  delay(50); // Pequeña pausa
}


// ------------------- DEFINICIÓN DE FUNCIONES -------------------

/**
 * @brief Se conecta a la red WiFi.
 */
void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("Conectando a ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  // Espera a que la conexión se establezca
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.println("     .-.");
    Serial.println("   .'   `.");
    Serial.println("   :o_o   :");
    Serial.println("   |:_/|  |");
    Serial.println("  //   \\ \\");
    Serial.println(" (|     | )");
    Serial.println("/'\\_   _/`\\");
    Serial.println("\\___)=(___/");
  }

  Serial.println("");
  Serial.println("WiFi conectado");
  Serial.println("Dirección IP: ");
  Serial.println(WiFi.localIP());
}

/**
 * @brief Se ejecuta cada vez que llega un mensaje de un topic al que estamos suscritos.
 * @param topic El topic del mensaje.
 * @param payload El contenido del mensaje.
 * @param length La longitud del mensaje.
 */
void callback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Mensaje recibido [");
  Serial.print(topic);
  Serial.print("] ");

  // Convierte el payload a un String para poder manejarlo
  String mensaje = "";
  for (unsigned int i = 0; i < length; i++) {
    mensaje += (char)payload[i];
  }
  Serial.println(mensaje);

  // --- Control del servo por MQTT ---
  // Si el mensaje es para el topic de comando del servo
  if (strcmp(topic, topic_servo_comando) == 0) {

    // Condicional para giros predefinidos
    if (mensaje == "0") {
      Serial.println("Comando '0' recibido: Realizando barrido completo (0-180-0).");
      anguloServo = 180;
      for (int i = 0; i <= 180; i++) { miServo.write(i); delay(1); }
      for (int i = 180; i >= 0; i--) { miServo.write(i); delay(1); }
      miServo.write(anguloServo);

    } else if (mensaje == "1") {
      Serial.println("Comando '1' recibido: Realizando barrido completo (0-90-0).");
      // Giro a 90 grados
      for (int i = 0; i <= 90; i++) { miServo.write(i); delay(1); }
      for (int i = 90; i >= 0; i--) { miServo.write(i); delay(1); }
      anguloServo = 0; // Termina en la posición 0

    } else {
      // Si no es '0' o '1', se procesa como un ángulo específico
      int anguloRemoto = mensaje.toInt(); // Convierte el mensaje a un número entero
      
      // Mueve el servo al ángulo recibido, asegurándose que esté entre 0 y 180
      anguloRemoto = constrain(anguloRemoto, 0, 180);
      miServo.write(anguloRemoto);
      anguloServo = anguloRemoto; // Actualiza la variable de estado
      
      Serial.print("Servo movido a la posición remota: ");
      Serial.println(anguloServo);
    }

    // Publica inmediatamente el nuevo estado del servo
    client.publish(topic_servo_estado, String(anguloServo).c_str(), true);
  }
}

/**
 * @brief Intenta conectarse al servidor MQTT. Si lo logra, se suscribe a los topics necesarios.
 */
void reconnect() {
  // Bucle hasta que se logre la reconexión
  while (!client.connected()) {
    Serial.print("Intentando conexión MQTT...");
    // Crea un ID de cliente aleatorio
    String clientId = "ESP8266Client-";
    clientId += String(random(0xffff), HEX);
    
    // Intenta conectar
    if (client.connect(clientId.c_str())) {
      Serial.println("¡Conectado!");
      
      // Una vez conectado, se suscribe al topic para controlar el servo
      client.subscribe(topic_servo_comando);
      Serial.print("Suscrito al topic: ");
      Serial.println(topic_servo_comando);

    } else {
      Serial.print("falló, rc=");
      Serial.print(client.state());
      Serial.println(" intentando de nuevo en 1 segundos");
      // Espera 1 segundos antes de reintentar
      delay(1000);
    }
  }
}