#include <Arduino.h>
#include <DFRobotDFPlayerMini.h>
#include <WiFi.h>
#include <HTTPClient.h>       // Librería nativa para peticiones HTTPS y redirecciones automáticas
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
#define PIN_REED_STOP 4    // Reed switch de detención (imán a GND)

// --- PINES CAPACITIVOS REALES (TOUCH - GRAFITO) ---
#define PIN_LOCAL_1 32         // Canción 0001 local (Touch)
#define PIN_LOCAL_3 27         // Canción 0003 local (Touch)
#define PIN_TOUCH_TO_CIENCIAS 33 // Canción 0002 local + Enlace a CIENCIAS (Touch)
#define PIN_TOUCH_TO_HISTORIA 14 // Canción 0004 local + Enlace a HISTORIA (Touch)
#define UMBRAL_TOUCH 45   

// --- PINES DIGITALES (BOTONES A GND con PULLUP) ---
#define PIN_PISTA_5 2          // Pista 0005 Local (Botón)
#define PIN_PISTA_6 22         // Pista 0006 Local (Botón)
#define PIN_BTN_TO_CIENCIAS 18 // Pista 0002 Local + Enlace a CIENCIAS (Botón)
#define PIN_BTN_TO_HISTORIA 23 // Pista 0004 Local + Enlace a HISTORIA (Botón)
#define PIN_NEXT_FOLDER 21     // Avanzar canciones 7-10 (Botón)
#define PIN_PREV_FOLDER 19     // Retroceder canciones 7-10 (Botón)

HardwareSerial segundoSerial(2);
DFRobotDFPlayerMini miDFPlayer;

// Variables de estado
bool touchStates[2] = {false, false};                     // Estado de los 2 sensores touch independientes (Pistas 1 y 3)
bool btnStates[4] = {true, true, true, true};             // Estado de los 4 botones independientes (5, 6, Next, Prev)
bool stopPresionado = false;

// Banderas globales de intercomunicador para evaluar redundancia dual
bool cienciasEncendidoRemoto = false;
bool historiaEncendidoRemoto = false;

// --- CONTROL DE RECORRIDO EN CARPETA MP3 (Pistas 0007 a 0010) ---
int cancionCarpeta01 = 7;       
const int minCancionesCarpeta01 = 7; 
const int maxCancionesCarpeta01 = 10; 

// --- VARIABLES METROLÓGICAS CENTRALIZADAS ---
unsigned long tiempoInicio = 0;
bool cronometroActivo = false;

// Historial acumulado en la memoria de Mates
unsigned long segundosMates = 0;
unsigned long segundosCiencias = 0;
unsigned long segundosHistoria = 0;

// Función que calcula porcentajes, determina el más interesante, despacha a Google Cloud y reinicia contadores
void procesarYEnviarReporteConsolidado() {
  HTTPClient http;
  
  // URL de tu aplicación web de Google Apps Script
  String urlCompleta = "https://script.google.com/macros/s/AKfycbyoJ9GKsRXwiQsMS3unBMM1zNGMUoXQkBoBZMu46W_OTK5IzKsZvrh7_vh9YpihIEym/exec";
  
  unsigned long tiempoTotalGeneral = segundosMates + segundosCiencias + segundosHistoria;
  
  // Evitamos divisiones para cero si el total general es cero
  float porcMates = (tiempoTotalGeneral > 0) ? ((float)segundosMates / tiempoTotalGeneral) * 100.0 : 0.0;
  float porcCiencias = (tiempoTotalGeneral > 0) ? ((float)segundosCiencias / tiempoTotalGeneral) * 100.0 : 0.0;
  float porcHistoria = (tiempoTotalGeneral > 0) ? ((float)segundosHistoria / tiempoTotalGeneral) * 100.0 : 0.0;
  
  // Determinar cuál es el tema más interesante
  String libroInteresante = "Ninguno";
  unsigned long maxTiempo = 0;
  
  if (segundosMates > maxTiempo) { maxTiempo = segundosMates; libroInteresante = "Matematicas"; }
  if (segundosCiencias > maxTiempo) { maxTiempo = segundosCiencias; libroInteresante = "Ciencias"; }
  if (segundosHistoria > maxTiempo) { maxTiempo = segundosHistoria; libroInteresante = "Historia"; }
  
  // Formateamos los espacios manualmente como %20 para la URL
  String lineaVeredictoURLEncoded = "De%20momento%20el%20tema%20mas%20interesante%20para%20el%20nino%20es%20" + libroInteresante;
  
  // Codificamos la URI adjuntando todas las variables calculadas de forma estricta en minúsculas
  String urlConDatos = urlCompleta + 
                       "?mates=" + String(segundosMates) + "&pMates=" + String(porcMates, 1) + "%25" +
                       "&ciencias=" + String(segundosCiencias) + "&pCiencias=" + String(porcCiencias, 1) + "%25" +
                       "&historia=" + String(segundosHistoria) + "&pHistoria=" + String(porcHistoria, 1) + "%25" +
                       "&veredicto=" + lineaVeredictoURLEncoded;
  
  Serial.println("\n[HTTPS CENTRAL] Despachando métricas consolidadas acumuladas a Google Cloud...");
  http.begin(urlConDatos);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  
  int httpCode = http.GET();
  if (httpCode == HTTP_CODE_OK) {
    String respuesta = http.getString();
    Serial.print("[HTTPS CENTRAL] Google Cloud responde: "); Serial.println(respuesta);
    Serial.println(" -> ¡ÉXITO TOTAL! Reporte consolidado enviado.");
    
    // REINICIO COMPLETO DE LOS CONTADORES TRAS ENVÍO EXITOSO
    segundosMates = 0;
    segundosCiencias = 0;
    segundosHistoria = 0;
    Serial.println("[SISTEMA] Base de datos local reseteada a 0 segundos para la próxima sesión.");
  } else {
    Serial.print("[HTTPS CENTRAL] Fallo de envío. Código: "); Serial.println(httpCode);
    Serial.println("[SISTEMA] Los datos se retienen en memoria para reintento en el próximo ciclo.");
  }
  http.end();
}

void comenzarCronometro() {
  if (!cronometroActivo) {
    tiempoInicio = millis();
    cronometroActivo = true;
    Serial.println("[CRONÓMETRO] Conteo local de MATES iniciado.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\n--- ESP32: MATES (MASTER - CORRECCIÓN DUAL COMPLETA) ---"));
  
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW); 
  pinMode(PIN_BUSY, INPUT);
  
  // Configuración de pines pull-up internos para los botones físicos
  pinMode(PIN_REED_STOP, INPUT_PULLUP);
  pinMode(PIN_PISTA_5, INPUT_PULLUP);
  pinMode(PIN_PISTA_6, INPUT_PULLUP);
  pinMode(PIN_BTN_TO_CIENCIAS, INPUT_PULLUP);
  pinMode(PIN_BTN_TO_HISTORIA, INPUT_PULLUP);
  pinMode(PIN_NEXT_FOLDER, INPUT_PULLUP);
  pinMode(PIN_PREV_FOLDER, INPUT_PULLUP);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int timeoutWiFi = 0;
  while (WiFi.status() != WL_CONNECTED && timeoutWiFi < 20) { delay(500); timeoutWiFi++; }
  if(WiFi.status() == WL_CONNECTED) { 
    MDNS.begin("mates"); 
    udp.begin(port); 
    Serial.println("[WIFI] Conectado. Escuchando y guardando reportes UDP periféricos.");
  }

  segundoSerial.begin(9600, SERIAL_8N1, PIN_RX, PIN_TX);
  if (miDFPlayer.begin(segundoSerial, true, false)) { 
    delay(1000); miDFPlayer.volume(20); delay(100); miDFPlayer.disableLoop(); 
  }
}

void loop() {
  // INTERRUPCIÓN MAGNÉTICA LOCAL (REED SWITCH - IMÁN EN MATES)
  if (digitalRead(PIN_REED_STOP) == LOW) {
    if (!stopPresionado) {
      stopPresionado = true;
      miDFPlayer.stop();
      Serial.println("[SISTEMA] Mates interrumpido magnéticamente.");
      
      if (cronometroActivo) {
        unsigned long sesionActual = (millis() - tiempoInicio) / 1000;
        segundosMates += sesionActual; 
        cronometroActivo = false;
        Serial.print("[CRONÓMETRO] Sesión local de Mates: "); Serial.print(sesionActual); Serial.println("s");
      }
      
      Serial.println("[SISTEMA] Gatillo general activado. Enviando base de datos consolidada...");
      if (WiFi.status() == WL_CONNECTED) {
        procesarYEnviarReporteConsolidado(); 
      }
      delay(200); 
    }
  } else { stopPresionado = false; }

  // --- ESCUCHA UDP Y REGISTRO EN MEMORIA DE LOS PERIFÉRICOS ---
  if (WiFi.status() == WL_CONNECTED) {
    int packetSize = udp.parsePacket();
    if (packetSize > 0) {
      char packetBuffer[255];
      int len = udp.read(packetBuffer, 255);
      if (len > 0) { 
        packetBuffer[len] = 0; 
        String mensaje = String(packetBuffer); 
        mensaje.trim();
        
        if (mensaje == "PRENDER") { 
          digitalWrite(PIN_LED, HIGH); 
        } 
        else if (mensaje == "APAGAR") { 
          digitalWrite(PIN_LED, LOW); 
        }
        else if (mensaje.startsWith("CIENCIAS:")) {
          unsigned long tiempoRecibido = mensaje.substring(9).toInt();
          segundosCiencias += tiempoRecibido; 
          Serial.print("[ALMACENADO LOCAL] Ciencias guardó: "); Serial.print(tiempoRecibido); 
          Serial.print("s. Total acumulado Ciencias: "); Serial.print(segundosCiencias); Serial.println("s");
        }
        else if (mensaje.startsWith("HISTORIA:")) {
          unsigned long tiempoRecibido = mensaje.substring(9).toInt();
          segundosHistoria += tiempoRecibido; 
          Serial.print("[ALMACENADO LOCAL] Historia guardó: "); Serial.print(tiempoRecibido); 
          Serial.print("s. Total acumulado Historia: "); Serial.print(segundosHistoria); Serial.println("s");
        }
      }
    } else if (packetSize < 0) { 
      udp.stop(); delay(50); udp.begin(port); 
    }
  }

  // --- EVALUACIÓN DUAL DE INTERCOMUNICADORES EN PARALELO ---
  
  // 1. Evaluación para CIENCIAS (Touch 33 OR Botón 18)
  bool activarCiencias = (touchRead(PIN_TOUCH_TO_CIENCIAS) < UMBRAL_TOUCH) || (digitalRead(PIN_BTN_TO_CIENCIAS) == LOW);
  if (activarCiencias) {
    if (!cienciasEncendidoRemoto) {
      cienciasEncendidoRemoto = true;
      comenzarCronometro();
      miDFPlayer.playMp3Folder(2); // Pista 0002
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

  // 2. Evaluación para HISTORIA (Touch 14 OR Botón 23)
  bool activarHistoria = (touchRead(PIN_TOUCH_TO_HISTORIA) < UMBRAL_TOUCH) || (digitalRead(PIN_BTN_TO_HISTORIA) == LOW);
  if (activarHistoria) {
    if (!historiaEncendidoRemoto) {
      historiaEncendidoRemoto = true;
      comenzarCronometro();
      miDFPlayer.playMp3Folder(4); // Pista 0004
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress remoteIP = MDNS.queryHost("historia", 1000);
        if (remoteIP != IPAddress(0,0,0,0)) { udp.beginPacket(remoteIP, port); udp.print("PRENDER"); udp.endPacket(); }
      }
    }
  } else {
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
  if (touchRead(PIN_LOCAL_1) < UMBRAL_TOUCH) {
    if (!touchStates[0]) { touchStates[0] = true; comenzarCronometro(); miDFPlayer.playMp3Folder(1); }
  } else { touchStates[0] = false; }

  // PIN 27: Pista 0003 local
  if (touchRead(PIN_LOCAL_3) < UMBRAL_TOUCH) {
    if (!touchStates[1]) { touchStates[1] = true; comenzarCronometro(); miDFPlayer.playMp3Folder(3); }
  } else { touchStates[1] = false; }


  // --- LÓGICA DE BOTONES DIGITALES ---

  // PIN 2: PISTA 0005 LOCAL (BOTÓN)
  bool lectura2 = digitalRead(PIN_PISTA_5);
  if (lectura2 == LOW && btnStates[0] == HIGH) { comenzarCronometro(); miDFPlayer.playMp3Folder(5); delay(200); }
  btnStates[0] = lectura2;

  // PIN 22: PISTA 0006 LOCAL (BOTÓN)
  bool lectura22 = digitalRead(PIN_PISTA_6);
  if (lectura22 == LOW && btnStates[2] == HIGH) { comenzarCronometro(); miDFPlayer.playMp3Folder(6); delay(200); }
  btnStates[2] = lectura22;

  // PIN 21: ADELANTAR PISTA MP3 EN RANGO 7-10 (BOTÓN)
  bool lectura21 = digitalRead(PIN_NEXT_FOLDER);
  if (lectura21 == LOW && btnStates[1] == HIGH) {
    comenzarCronometro(); cancionCarpeta01++;
    if (cancionCarpeta01 > maxCancionesCarpeta01) cancionCarpeta01 = minCancionesCarpeta01;
    Serial.print("[MP3 CENTRAL] Avanzando a pista: "); Serial.println(cancionCarpeta01);
    miDFPlayer.playMp3Folder(cancionCarpeta01); delay(300); 
  }
  btnStates[1] = lectura21;

  // PIN 19: RETROCEDER PISTA MP3 EN RANGO 7-10 (BOTÓN)
  bool lectura19 = digitalRead(PIN_PREV_FOLDER);
  if (lectura19 == LOW && btnStates[3] == HIGH) {
    comenzarCronometro(); cancionCarpeta01--;
    if (cancionCarpeta01 < minCancionesCarpeta01) cancionCarpeta01 = maxCancionesCarpeta01;
    Serial.print("[MP3 CENTRAL] Retrocediendo a pista: "); Serial.println(cancionCarpeta01);
    miDFPlayer.playMp3Folder(cancionCarpeta01); delay(300); 
  }
  btnStates[3] = lectura19;

  delay(20);
}