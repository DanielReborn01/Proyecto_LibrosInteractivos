#include <Arduino.h>
#include <DFRobotDFPlayerMini.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <WiFiUdp.h>

// --- CONFIGURACIÓN WI-FI ---
const char* ssid = "OnePlus 12R";
const char* password = "12345678";

WiFiUDP udp;
const unsigned int port = 4210;

// --- PINES DE HARDWARE ---
#define PIN_RX 16         
#define PIN_TX 17         
#define PIN_BUSY 15       
#define PIN_LED 26         
#define PIN_REED_STOP 4    // Reed switch local de Ciencias (imán a GND)

// --- PINES CAPACITIVOS (TOUCH - GRAFITO) ---
#define PIN_TOUCH_1 32     // Pista 0001 local (Touch)
#define PIN_TOUCH_3 27     // Pista 0003 local (Touch)
#define PIN_TOUCH_TO_MATES 33    // Pista 0002 local + Enlace a MATES (Touch)
#define PIN_TOUCH_TO_HISTORIA 14 // Pista 0004 local + Enlace a HISTORIA (Touch)
#define UMBRAL_TOUCH 45   

// --- PINES DIGITALES (BOTONES A GND) ---
#define PIN_PISTA_5 2      // Pista 0005 Local (Botón)
#define PIN_PISTA_6 22     // Pista 0006 Local (Botón)
#define PIN_BTN_TO_MATES 18    // Pista 0002 Local + Enlace a MATES (Botón)
#define PIN_BTN_TO_HISTORIA 23 // Pista 0004 Local + Enlace a HISTORIA (Botón)
#define PIN_NEXT_FOLDER 21 // Avanzar canciones 7-10 (Botón)
#define PIN_PREV_FOLDER 19 // Retroceder canciones 7-10 (Botón)

HardwareSerial segundoSerial(2);
DFRobotDFPlayerMini miDFPlayer;

// Variables de estado
bool touchStates[4] = {false, false, false, false};       // Estado de los 4 sensores táctiles
bool btnStates[6] = {true, true, true, true, true, true}; // Estado de los 6 botones físicos
bool stopPresionado = false;

// Banderas globales de intercomunicador para evitar envíos UDP repetidos en el loop
bool matesEncendidoRemoto = false;
bool historiaEncendidoRemoto = false;

// --- CONTROL DE RECORRIDO EN CARPETA MP3 (Pistas 0007 a 0010) ---
int cancionCarpetaCiencias = 7;       
const int minCancionesCiencias = 7; 
const int maxCancionesCiencias = 10; 

// Variables de tiempo locales
unsigned long tiempoInicioLocal = 0;
unsigned long tiempoTranscurridoLocal = 0;
bool cronometroActivoLocal = false;

void comenzarCronometroLocal() {
  if (!cronometroActivoLocal) {
    tiempoInicioLocal = millis();
    cronometroActivoLocal = true;
    Serial.println("[CRONÓMETRO] Reproducción en Ciencias detectada. Conteo iniciado.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\n--- ESP32: CIENCIAS (MODO DUAL PARALELO ACTIVADO) ---"));
  
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW); 
  pinMode(PIN_BUSY, INPUT);
  
  // Configuración de pines pull-up internos para los botones físicos
  pinMode(PIN_REED_STOP, INPUT_PULLUP);
  pinMode(PIN_PISTA_5, INPUT_PULLUP);
  pinMode(PIN_PISTA_6, INPUT_PULLUP);
  pinMode(PIN_BTN_TO_MATES, INPUT_PULLUP);
  pinMode(PIN_BTN_TO_HISTORIA, INPUT_PULLUP);
  pinMode(PIN_NEXT_FOLDER, INPUT_PULLUP);
  pinMode(PIN_PREV_FOLDER, INPUT_PULLUP);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int timeoutWiFi = 0;
  while (WiFi.status() != WL_CONNECTED && timeoutWiFi < 20) { delay(500); timeoutWiFi++; }
  if(WiFi.status() == WL_CONNECTED) { 
    MDNS.begin("ciencias"); 
    udp.begin(port);
    Serial.println("[WIFI] Conectado. Sistema dual de Ciencias listo.");
  }

  segundoSerial.begin(9600, SERIAL_8N1, PIN_RX, PIN_TX);
  if (miDFPlayer.begin(segundoSerial, true, false)) { 
    delay(1000); miDFPlayer.volume(20); delay(100); miDFPlayer.disableLoop(); 
  }
}

void loop() {
  // INTERRUPCIÓN MAGNÉTICA LOCAL (REED SWITCH - IMÁN EN CIENCIAS)
  if (digitalRead(PIN_REED_STOP) == LOW) {
    if (!stopPresionado) {
      stopPresionado = true;
      miDFPlayer.stop();
      Serial.println("[SISTEMA] Ciencias interrumpido por imán.");
      
      if (cronometroActivoLocal) {
        tiempoTranscurridoLocal = (millis() - tiempoInicioLocal) / 1000;
        cronometroActivoLocal = false;
        Serial.print("[CRONÓMETRO] Tiempo de sesión Ciencias: "); Serial.print(tiempoTranscurridoLocal); Serial.println("s");
        
        if (WiFi.status() == WL_CONNECTED) {
          IPAddress masterIP = MDNS.queryHost("mates", 1500);
          if (masterIP != IPAddress(0,0,0,0)) {
            udp.beginPacket(masterIP, port);
            udp.print("CIENCIAS:" + String(tiempoTranscurridoLocal)); 
            udp.endPacket();
            Serial.println("[UDP DESPACHO] Datos de Ciencias enviados con éxito a Mates.");
          }
        }
      }
      delay(200); 
    }
  } else { stopPresionado = false; }

  // ESCUCHA UDP PARA EL LED PROPIO DE CIENCIAS
  if (WiFi.status() == WL_CONNECTED) {
    int packetSize = udp.parsePacket();
    if (packetSize > 0) {
      char packetBuffer[255];
      int len = udp.read(packetBuffer, 255);
      if (len > 0) { 
        packetBuffer[len] = 0; 
        String mensaje = String(packetBuffer); mensaje.trim();
        if (mensaje == "PRENDER") { digitalWrite(PIN_LED, HIGH); } 
        else if (mensaje == "APAGAR") { digitalWrite(PIN_LED, LOW); }
      }
    } else if (packetSize < 0) { 
      udp.stop(); delay(50); udp.begin(port); 
    }
  }

  // --- CONTROL COLECTIVO DE INTERCOMUNICADORES (EVALUACIÓN DUAL) ---
  
  // 1. Evaluación para MATES (Touch 33 OR Botón 18)
  bool activarMates = (touchRead(PIN_TOUCH_TO_MATES) < UMBRAL_TOUCH) || (digitalRead(PIN_BTN_TO_MATES) == LOW);
  
  if (activarMates) {
    // Si se activa por primera vez usando cualquiera de los dos métodos
    if (!matesEncendidoRemoto) {
      matesEncendidoRemoto = true;
      comenzarCronometroLocal();
      miDFPlayer.playMp3Folder(2); // Reproduce pista 0002
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("mates", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("PRENDER"); udp.endPacket(); }
      }
    }
  } else {
    // Si se liberan ambos métodos a la vez
    if (matesEncendidoRemoto) {
      matesEncendidoRemoto = false;
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("mates", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("APAGAR"); udp.endPacket(); }
      }
    }
  }

  // 2. Evaluación para HISTORIA (Touch 14 OR Botón 23)
  bool activarHistoria = (touchRead(PIN_TOUCH_TO_HISTORIA) < UMBRAL_TOUCH) || (digitalRead(PIN_BTN_TO_HISTORIA) == LOW);
  
  if (activarHistoria) {
    // Si se activa por primera vez usando cualquiera de los dos métodos
    if (!historiaEncendidoRemoto) {
      historiaEncendidoRemoto = true;
      comenzarCronometroLocal();
      miDFPlayer.playMp3Folder(4); // Reproduce pista 0004
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("historia", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("PRENDER"); udp.endPacket(); }
      }
    }
  } else {
    // Si se liberan ambos métodos a la vez
    if (historiaEncendidoRemoto) {
      historiaEncendidoRemoto = false;
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("historia", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("APAGAR"); udp.endPacket(); }
      }
    }
  }


  // --- LÓGICA DE SENSORES CAPACITIVOS INDEPENDIENTES ---

  // PIN 32: Pista 0001 local
  if (touchRead(PIN_TOUCH_1) < UMBRAL_TOUCH) {
    if (!touchStates[0]) { touchStates[0] = true; comenzarCronometroLocal(); miDFPlayer.playMp3Folder(1); }
  } else { touchStates[0] = false; }

  // PIN 27: Pista 0003 local
  if (touchRead(PIN_TOUCH_3) < UMBRAL_TOUCH) {
    if (!touchStates[2]) { touchStates[2] = true; comenzarCronometroLocal(); miDFPlayer.playMp3Folder(3); }
  } else { touchStates[2] = false; }


  // --- LÓGICA DE BOTONES DIGITALES RESTANTES ---

  // PIN 2: PISTA 0005 LOCAL (BOTÓN)
  bool lectura2 = digitalRead(PIN_PISTA_5);
  if (lectura2 == LOW && btnStates[0] == HIGH) { comenzarCronometroLocal(); miDFPlayer.playMp3Folder(5); delay(200); }
  btnStates[0] = lectura2;

  // PIN 22: PISTA 0006 LOCAL (BOTÓN)
  bool lectura22 = digitalRead(PIN_PISTA_6);
  if (lectura22 == LOW && btnStates[2] == HIGH) { comenzarCronometroLocal(); miDFPlayer.playMp3Folder(6); delay(200); }
  btnStates[2] = lectura22;

  // PIN 21: ADELANTAR PISTA MP3 EN RANGO 7-10 (BOTÓN)
  bool lectura21 = digitalRead(PIN_NEXT_FOLDER);
  if (lectura21 == LOW && btnStates[1] == HIGH) {
    comenzarCronometroLocal(); cancionCarpetaCiencias++;
    if (cancionCarpetaCiencias > maxCancionesCiencias) cancionCarpetaCiencias = minCancionesCiencias;
    Serial.print("[MP3 CIENCIAS] Avanzando a pista: "); Serial.println(cancionCarpetaCiencias);
    miDFPlayer.playMp3Folder(cancionCarpetaCiencias); delay(300); 
  }
  btnStates[1] = lectura21;

  // PIN 19: RETROCEDER PISTA MP3 EN RANGO 7-10 (BOTÓN)
  bool lectura19 = digitalRead(PIN_PREV_FOLDER);
  if (lectura19 == LOW && btnStates[3] == HIGH) {
    comenzarCronometroLocal(); cancionCarpetaCiencias--;
    if (cancionCarpetaCiencias < minCancionesCiencias) cancionCarpetaCiencias = maxCancionesCiencias;
    Serial.print("[MP3 CIENCIAS] Retrocediendo a pista: "); Serial.println(cancionCarpetaCiencias);
    miDFPlayer.playMp3Folder(cancionCarpetaCiencias); delay(300); 
  }
  btnStates[3] = lectura19;

  delay(20);
}