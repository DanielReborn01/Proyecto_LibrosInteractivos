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
#define PIN_REED_STOP 4    // Reed switch local de Historia (imán a GND)

// --- PINES CAPACITIVOS REALES (TOUCH - GRAFITO) ---
#define PIN_TOUCH_1 32           // Pista 0001 local (Touch)
#define PIN_TOUCH_3 27           // Pista 0003 local (Touch)
#define PIN_TOUCH_TO_MATES 33    // Pista 0002 local + Enlace a MATES (Touch)
#define PIN_TOUCH_TO_CIENCIAS 14 // Pista 0004 local + Enlace a CIENCIAS (Touch)
#define UMBRAL_TOUCH 45   

// --- PINES DIGITALES SEGUROS PARA DEV MODULE (BOTONES A GND) ---
#define PIN_PISTA_5 25           // ¡CAMBIADO AL PIN 25 LIBRE DE RUIDO! Pista 0005 Local (Botón)
#define PIN_PISTA_6 22           // Pista 0006 Local (Botón)
#define PIN_BTN_TO_MATES 18      // Pista 0002 Local + Enlace a MATES (Botón)
#define PIN_BTN_TO_CIENCIAS 23   // Pista 0004 Local + Enlace a CIENCIAS (Botón)
#define PIN_NEXT_FOLDER 21       // Avanzar canciones 7-10 (Botón)
#define PIN_PREV_FOLDER 19       // Retroceder canciones 7-10 (Botón)

HardwareSerial segundoSerial(2);
DFRobotDFPlayerMini miDFPlayer;

// Variables de estado
bool touchStates[2] = {false, false};                     
bool btnStates[4] = {true, true, true, true};             
bool stopPresionado = false;

// Banderas globales de intercomunicador
bool matesEncendidoRemoto = false;
bool cienciasEncendidoRemoto = false;

// --- CONTROL DE RECORRIDO EN CARPETA MP3 (Pistas 0007 a 0010) ---
int cancionCarpetaHistoria = 7;       
const int minCancionesHistoria = 7; 
const int maxCancionesHistoria = 10; 

// Variables de tiempo locales
unsigned long tiempoInicioLocal = 0;
unsigned long tiempoTranscurridoLocal = 0;
bool cronometroActivoLocal = false;

void comenzarCronometroLocal() {
  if (!cronometroActivoLocal) {
    tiempoInicioLocal = millis();
    cronometroActivoLocal = true;
    Serial.println("[CRONÓMETRO] Reproducción en Historia detectada. Conteo iniciado.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000); // Retardo extra de seguridad al bootear para estabilizar voltajes
  Serial.println(F("\n--- ESP32 DEV MODULE: HISTORIA (VERSION ESTABLE SEGURA) ---"));
  
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW); 
  pinMode(PIN_BUSY, INPUT);
  
  // Asignación estricta de Pull-Ups internos en pines limpios
  pinMode(PIN_REED_STOP, INPUT_PULLUP);
  pinMode(PIN_PISTA_5, INPUT_PULLUP);
  pinMode(PIN_PISTA_6, INPUT_PULLUP);
  pinMode(PIN_BTN_TO_MATES, INPUT_PULLUP);
  pinMode(PIN_BTN_TO_CIENCIAS, INPUT_PULLUP);
  pinMode(PIN_NEXT_FOLDER, INPUT_PULLUP);
  pinMode(PIN_PREV_FOLDER, INPUT_PULLUP);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int timeoutWiFi = 0;
  while (WiFi.status() != WL_CONNECTED && timeoutWiFi < 20) { delay(500); timeoutWiFi++; }
  if(WiFi.status() == WL_CONNECTED) { 
    MDNS.begin("historia"); 
    udp.begin(port);
    Serial.println("[WIFI] Conectado. Nodo Historia simétrico activo.");
  }

  segundoSerial.begin(9600, SERIAL_8N1, PIN_RX, PIN_TX);
  if (miDFPlayer.begin(segundoSerial, true, false)) { 
    delay(1000); miDFPlayer.volume(20); delay(100); miDFPlayer.disableLoop(); 
  }
}

void loop() {
  // INTERRUPCIÓN MAGNÉTICA LOCAL (REED SWITCH - IMÁN EN HISTORIA)
  if (digitalRead(PIN_REED_STOP) == LOW) {
    if (!stopPresionado) {
      stopPresionado = true;
      miDFPlayer.stop();
      Serial.println("[SISTEMA] Historia interrumpido por imán.");
      
      if (cronometroActivoLocal) {
        tiempoTranscurridoLocal = (millis() - tiempoInicioLocal) / 1000;
        cronometroActivoLocal = false;
        Serial.print("[CRONÓMETRO] Tiempo de sesión Historia: "); Serial.print(tiempoTranscurridoLocal); Serial.println("s");
        
        if (WiFi.status() == WL_CONNECTED) {
          IPAddress masterIP = MDNS.queryHost("mates", 1500);
          if (masterIP != IPAddress(0,0,0,0)) {
            udp.beginPacket(masterIP, port);
            udp.print("HISTORIA:" + String(tiempoTranscurridoLocal)); 
            udp.endPacket();
            Serial.println("[UDP DESPACHO] Datos enviados a Mates.");
          }
        }
      }
      delay(200); 
    }
  } else { stopPresionado = false; }

  // ESCUCHA UDP PARA EL LED PROPIO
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
    }
  }

  // --- CONTROL COLECTIVO DE INTERCOMUNICADORES (EVALUACIÓN DUAL PARALELA) ---
  
  // 1. Evaluación para MATES (Touch 33 OR Botón 18)
  bool activarMates = (touchRead(PIN_TOUCH_TO_MATES) < UMBRAL_TOUCH) || (digitalRead(PIN_BTN_TO_MATES) == LOW);
  if (activarMates) {
    if (!matesEncendidoRemoto) {
      matesEncendidoRemoto = true;
      comenzarCronometroLocal();
      miDFPlayer.playMp3Folder(2); 
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("mates", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("PRENDER"); udp.endPacket(); }
      }
    }
  } else {
    if (matesEncendidoRemoto) {
      matesEncendidoRemoto = false;
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("mates", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("APAGAR"); udp.endPacket(); }
      }
    }
  }

  // 2. Evaluación para CIENCIAS (Touch 14 OR Botón 23)
  bool activarCiencias = (touchRead(PIN_TOUCH_TO_CIENCIAS) < UMBRAL_TOUCH) || (digitalRead(PIN_BTN_TO_CIENCIAS) == LOW);
  if (activarCiencias) {
    if (!cienciasEncendidoRemoto) {
      cienciasEncendidoRemoto = true;
      comenzarCronometroLocal();
      miDFPlayer.playMp3Folder(4); 
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("ciencias", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("PRENDER"); udp.endPacket(); }
      }
    }
  } else {
    if (cienciasEncendidoRemoto) {
      cienciasEncendidoRemoto = false;
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("ciencias", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("APAGAR"); udp.endPacket(); }
      }
    }
  }

  // --- LÓGICA DE SENSORES CAPACITIVOS INDEPENDIENTES ---
  if (touchRead(PIN_TOUCH_1) < UMBRAL_TOUCH) {
    if (!touchStates[0]) { touchStates[0] = true; comenzarCronometroLocal(); miDFPlayer.playMp3Folder(1); }
  } else { touchStates[0] = false; }

  if (touchRead(PIN_TOUCH_3) < UMBRAL_TOUCH) {
    if (!touchStates[1]) { touchStates[1] = true; comenzarCronometroLocal(); miDFPlayer.playMp3Folder(3); }
  } else { touchStates[1] = false; }


  // --- LÓGICA DE BOTONES DIGITALES ANTIRREBOTE ---

  // PIN 25: PISTA 0005 LOCAL
  bool lectura25 = digitalRead(PIN_PISTA_5);
  if (lectura25 == LOW && btnStates[0] == HIGH) { 
    delay(40); if(digitalRead(PIN_PISTA_5) == LOW) { comenzarCronometroLocal(); miDFPlayer.playMp3Folder(5); }
  }
  btnStates[0] = lectura25;

  // PIN 22: PISTA 0006 LOCAL
  bool lectura22 = digitalRead(PIN_PISTA_6);
  if (lectura22 == LOW && btnStates[2] == HIGH) { 
    delay(40); if(digitalRead(PIN_PISTA_6) == LOW) { comenzarCronometroLocal(); miDFPlayer.playMp3Folder(6); }
  }
  btnStates[2] = lectura22;

  // PIN 21: ADELANTAR PISTA
  bool lectura21 = digitalRead(PIN_NEXT_FOLDER);
  if (lectura21 == LOW && btnStates[1] == HIGH) {
    delay(40);
    if(digitalRead(PIN_NEXT_FOLDER) == LOW) {
      comenzarCronometroLocal(); cancionCarpetaHistoria++;
      if (cancionCarpetaHistoria > maxCancionesHistoria) cancionCarpetaHistoria = minCancionesHistoria;
      miDFPlayer.playMp3Folder(cancionCarpetaHistoria);
    }
  }
  btnStates[1] = lectura21;

  // PIN 19: RETROCEDER PISTA
  bool lectura19 = digitalRead(PIN_PREV_FOLDER);
  if (lectura19 == LOW && btnStates[3] == HIGH) {
    delay(40);
    if(digitalRead(PIN_PREV_FOLDER) == LOW) {
      comenzarCronometroLocal(); cancionCarpetaHistoria--;
      if (cancionCarpetaHistoria < minCancionesHistoria) cancionCarpetaHistoria = maxCancionesHistoria;
      miDFPlayer.playMp3Folder(cancionCarpetaHistoria);
    }
  }
  btnStates[3] = lectura19;

  delay(20);
}      