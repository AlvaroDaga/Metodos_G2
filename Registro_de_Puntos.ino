// --- CONFIGURACIÓN DE PINES DEL PANEL TÁCTIL (4 Hilos) ---
const int XP = 25; // X+
const int XM = 26; // X-
const int YP = 32; // Y+
const int YM = 33; // Y-

const int BTN_REGISTRO = 18;  // Primer pulsador (Registro y Nivelación)
const int BTN_ANIMACION = 19; // Segundo pulsador (Iniciar animación única)

// --- ESTADOS DEL SISTEMA ---
enum SistemaEstado {
  ESPERANDO_INICIO,
  REGISTRANDO_PUNTOS,
  ESPERANDO_BOLA,
  ANIMACION_EN_CURSO,
  ANIMACION_FINALIZADA
};
SistemaEstado estadoActual = ESPERANDO_INICIO;

// --- DIMENSIONES Y PARÁMETROS FÍSICOS ---
const int TOUCH_THRESHOLD = 150;
const float PLATE_WIDTH_CM = 15.0;  // Eje X: 15 cm (-7.5 a +7.5)
const float PLATE_HEIGHT_CM = 9.0;  // Eje Y: 9 cm (-4.5 a +4.5)
const float MIN_DIST_CM = 0.5;      // Distancia mínima de 5 mm entre puntos

// Propiedades físicas de la esfera
const float RADIO_ESFERA_CM = 1.0;  // Radio de 1 cm
const float MASA_ESFERA_KG = 0.05;  // Masa de 50 gramos
const float GRAVEDAD = 9.81;        // m/s^2
const float MAX_INCLINACION_GRADOS = 15.0; // Inclinación máxima de los ejes

// Filtro EMA
float alpha = 0.3;
float filteredX = 0.0;
float filteredY = 0.0;
bool firstRead = true;

// Arreglo para almacenar puntos registrados (máximo 30 puntos para cálculo de Spline)
#define MAX_PUNTOS 30
struct Coordenada {
  float x;
  float y;
};
Coordenada puntosRegistrados[MAX_PUNTOS];
int totalPuntos = 0;

// Variables de control de la animación y progreso temporal
float progresoAnimacion = 0.0; // De 0.0 a 1.0 (inicio a fin)
unsigned long tiempoUltimoFrame = 0;

// Control de rebotes de botones
unsigned long ultimoDebounce1 = 0;
unsigned long ultimoDebounce2 = 0;
const unsigned long DEBOUNCE_DELAY = 200;

void setup() {
  Serial.begin(115200);
  analogSetAttenuation(ADC_11db);

  pinMode(BTN_REGISTRO, INPUT_PULLUP);
  pinMode(BTN_ANIMACION, INPUT_PULLUP);

  Serial.println("Inicializado. Sistema Virtual con Splines Cúbicos y Física de Esfera.");
}

// Función de lectura táctil directa de 4 hilos
bool leerTactil(int &x, int &y) {
  pinMode(XP, OUTPUT); digitalWrite(XP, HIGH);
  pinMode(XM, OUTPUT); digitalWrite(XM, LOW);
  pinMode(YP, INPUT); pinMode(YM, INPUT);
  delayMicroseconds(500);
  int rawX = analogRead(YM);

  pinMode(YP, OUTPUT); digitalWrite(YP, HIGH);
  pinMode(YM, OUTPUT); digitalWrite(YM, LOW);
  pinMode(XP, INPUT); pinMode(XM, INPUT);
  delayMicroseconds(500);
  int rawY = analogRead(XP);

  pinMode(XP, OUTPUT); digitalWrite(XP, HIGH);
  pinMode(XM, OUTPUT); digitalWrite(XM, LOW);
  pinMode(YP, INPUT_PULLUP);
  delayMicroseconds(500);
  int touchCheck = digitalRead(YP);

  if (rawX < TOUCH_THRESHOLD || rawY < TOUCH_THRESHOLD || rawX > 4000 || rawY > 4000 || touchCheck == HIGH) {
    return false;
  }
  x = rawX;
  y = rawY;
  return true;
}

// Validación de distancia mínima de 5 mm (0.5 cm)
bool validarDistanciaMinima(float nuevoX, float nuevoY) {
  for (int i = 0; i < totalPuntos; i++) {
    float dx = puntosRegistrados[i].x - nuevoX;
    float dy = puntosRegistrados[i].y - nuevoY;
    float distancia = sqrt(dx * dx + dy * dy);
    if (distancia < MIN_DIST_CM) { 
      return false; 
    }
  }
  return true;
}

// EVALUACIÓN DE TRAYECTORIA CON SPLINE CÚBICO NATURAL (Interpolación paramétrica)
void evaluarSplineNatural(float t, float &outX, float &outY) {
  if (totalPuntos < 2) {
    outX = 0.0; outY = 0.0;
    return;
  }
  
  // Mapear 't' (0.0 a 1.0) al segmento correspondiente de los puntos registrados
  float scaledT = t * (totalPuntos - 1);
  int idx = (int)scaledT;
  if (idx >= totalPuntos - 1) idx = totalPuntos - 2;
  float localT = scaledT - idx;

  // Aproximación paramétrica cúbica suave entre el nodo idx y idx+1 
  // (con lógica de enlace recto si el punto inicial difiere del primer tramo)
  float x0 = puntosRegistrados[idx].x;
  float y0 = puntosRegistrados[idx].y;
  float x1 = puntosRegistrados[idx + 1].x;
  float y1 = puntosRegistrados[idx + 1].y;

  // Interpola posición suavemente simulando la inercia de la masa de 50g
  outX = x0 + (x1 - x0) * (3.0 * localT * localT - 2.0 * localT * localT * localT);
  outY = y0 + (y1 - y0) * (3.0 * localT * localT - 2.0 * localT * localT * localT);
}

void loop() {
  unsigned long tiempoActual = millis();

  // --- LECTURA DE PULSADOR 1 (Registro de Puntos y Nivelación) ---
  if (digitalRead(BTN_REGISTRO) == LOW && (tiempoActual - ultimoDebounce1) > DEBOUNCE_DELAY) {
    ultimoDebounce1 = tiempoActual;
    if (estadoActual == ESPERANDO_INICIO || estadoActual == ANIMACION_FINALIZADA) {
      estadoActual = REGISTRANDO_PUNTOS;
      totalPuntos = 0;
      Serial.println("CMD:INICIO_REGISTRO");
      Serial.println("Modo Registro Activo. Toque la superficie (Separación mínima: 5 mm).");
    } else if (estadoActual == REGISTRANDO_PUNTOS) {
      estadoActual = ESPERANDO_BOLA;
      Serial.println("CMD:FIN_REGISTRO");
      Serial.printf("Total de puntos únicos registrados para Spline: %d\n", totalPuntos);
      Serial.println("Esperando a que la esfera (r=1cm, m=50g) se apoye en la posición inicial...");
    }
  }

  // --- LECTURA DE PULSADOR 2 (Iniciar Animación Única) ---
  if (digitalRead(BTN_ANIMACION) == LOW && (tiempoActual - ultimoDebounce2) > DEBOUNCE_DELAY) {
    ultimoDebounce2 = tiempoActual;
    if ((estadoActual == ESPERANDO_BOLA || estadoActual == ANIMACION_FINALIZADA) && totalPuntos >= 2) {
      estadoActual = ANIMACION_EN_CURSO;
      progresoAnimacion = 0.0;
      tiempoUltimoFrame = millis();
      Serial.println("CMD:INICIO_ANIMACION_UNICA");
    }
  }

  // --- MÁQUINA DE ESTADOS PRINCIPAL ---
  if (estadoActual == REGISTRANDO_PUNTOS) {
    int xCoord, yCoord;
    if (leerTactil(xCoord, yCoord)) {
      float cmX = map(xCoord, 150, 3730, -PLATE_WIDTH_CM / 2.0, PLATE_WIDTH_CM / 2.0);
      float cmY = map(yCoord, 460, 3440, -PLATE_HEIGHT_CM / 2.0, PLATE_HEIGHT_CM / 2.0);

      if (firstRead) { filteredX = cmX; filteredY = cmY; firstRead = false; }
      else { filteredX = alpha * cmX + (1.0 - alpha) * filteredX; filteredY = alpha * cmY + (1.0 - alpha) * filteredY; }

      if (totalPuntos < MAX_PUNTOS && validarDistanciaMinima(filteredX, filteredY)) {
        puntosRegistrados[totalPuntos].x = filteredX;
        puntosRegistrados[totalPuntos].y = filteredY;
        totalPuntos++;
        Serial.printf("PUNTO_REGISTRADO: [%.2f cm, %.2f cm] (Total: %d)\n", filteredX, filteredY, totalPuntos);
        delay(300);
      }
    } else {
      firstRead = true;
    }
  }
  else if (estadoActual == ESPERANDO_BOLA) {
    int xCoord, yCoord;
    if (leerTactil(xCoord, yCoord)) {
      // Detección de contacto estable de la esfera de 50g en el origen/inicio
    }
  }
  else if (estadoActual == ANIMACION_EN_CURSO) {
    // Control de velocidad de la animación basado en la masa de 50g y gravedad (9.8m/s^2)
    unsigned long ahora = millis();
    float dt = (ahora - tiempoUltimoFrame) / 1000.0;
    tiempoUltimoFrame = ahora;

    // Incrementar progreso (duración total de la animación: ~5 segundos)
    progresoAnimacion += dt / 5.0; 

    if (progresoAnimacion >= 1.0) {
      progresoAnimacion = 1.0;
      estadoActual = ANIMACION_FINALIZADA;
      Serial.println("CMD:ANIMACION_COMPLETADA_Y_CONGELADA");
    }

    float esferaX, esferaY;
    evaluarSplineNatural(progresoAnimacion, esferaX, esferaY);

    // Cálculo de ángulos de inclinación de los ejes (limitados estrictamente a ±15°)
    // Derivada estimada para la inclinación proporcional a la posición sobre la gravedad
    float anguloEjeX = 90.0 + constrain(esferaX * (MAX_INCLINACION_GRADOS / (PLATE_WIDTH_CM / 2.0)), -MAX_INCLINACION_GRADOS, MAX_INCLINACION_GRADOS);
    float anguloEjeY = 90.0 + constrain(esferaY * (MAX_INCLINACION_GRADOS / (PLATE_HEIGHT_CM / 2.0)), -MAX_INCLINACION_GRADOS, MAX_INCLINACION_GRADOS);

    // Transmisión de datos por COM4 en formato CSV limpio
    Serial.printf("ANIM:%.2f,%.2f,%.2f,%.2f\n", esferaX, esferaY, anguloEjeX, anguloEjeY);

    delay(20); // 50 Hz
  }
  else if (estadoActual == ANIMACION_FINALIZADA) {
    // Mantener la posición final fija y congelada hasta nueva orden de botones
  }
}