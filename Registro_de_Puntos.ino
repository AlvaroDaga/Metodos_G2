//Configuración del panel táctil
const int XP = 25; // X+
const int XM = 26; // X-
const int YP = 32; // Y+
const int YM = 33; // Y-

const int BTN_REGISTRO = 18;  // Primer pulsador (Registro / Fin registro)
const int BTN_ANIMACION = 19; // Segundo pulsador (Iniciar animación única)

//Estados del Sistema
enum SistemaEstado {
  ESPERANDO_INICIO,
  REGISTRANDO_PUNTOS,
  ESPERANDO_BOLA,
  ANIMACION_EN_CURSO,
  ANIMACION_FINALIZADA
};
SistemaEstado estadoActual = ESPERANDO_INICIO;

//dimensiones y Parámetros Físicos
const int umbral = 150;            //Umbral minimo de sensado
const float largoPlato = 15.0;            // Eje X: [-7.5, +7.5] cm
const float anchoPlato = 9.0;         // Eje Y: [-4.5, +4.5] cm
const float sepaMin = 0.5;             // Separación mínima: 5 mm
const float radioEsfera = 1.0;         // r = 1 cm
const float masa_kg = 0.05;         // m = 50 g
const float gravedad = 981.0;        // 9.81 m/s^2 = 981 cm/s^2
const float inclinacionMax = 15.0; // Límite ±15°
const float tiempo = 5.0;      // Duración total del recorrido

// Filtro EMA
const float alphaEMA = 0.3;
float filteredX = 0.0;
float filteredY = 0.0;
bool firstRead = true;

// Almacenamiento de puntos y coeficientes del Spline Cúbico Natural
#define MAX_PUNTOS 32
struct Coordenada {
  float x;
  float y;
};
Coordenada puntosRegistrados[MAX_PUNTOS];
int totalPuntos = 0;

// Nodos de trayectoria final (incluye punto inicial de la esfera + puntos registrados)
Coordenada nodosSpline[MAX_PUNTOS + 1];
int nNodos = 0;
float Mx[MAX_PUNTOS + 1]; // Segundas derivadas en X
float My[MAX_PUNTOS + 1]; // Segundas derivadas en Y
float hSegmento = 1.0;

bool bolaDetectada = false;
Coordenada posInicialBola = {0.0, 0.0};

unsigned long tiempoInicioAnim = 0;
unsigned long ultimoDebounce1 = 0;
unsigned long ultimoDebounce2 = 0;
const unsigned long DEBOUNCE_DELAY = 200;

void setup() {
  Serial.begin(115200);
  analogSetAttenuation(ADC_11db);
  pinMode(BTN_REGISTRO, INPUT_PULLUP);
  pinMode(BTN_ANIMACION, INPUT_PULLUP);
  Serial.println("SYSTEM: Listo. Presione Boton 1 para iniciar registro.");
}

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

  if (rawX < umbral || rawY < umbral || rawX > 4000 || rawY > 4000 || touchCheck == HIGH) {
    return false;
  }
  x = rawX;
  y = rawY;
  return true;
}

bool validarDistanciaMinima(float nuevoX, float nuevoY) {
  for (int i = 0; i < totalPuntos; i++) {
    float dx = puntosRegistrados[i].x - nuevoX;
    float dy = puntosRegistrados[i].y - nuevoY;
    if (sqrt(dx * dx + dy * dy) < sepaMin) return false;
  }
  return true;
}

//Splin Cubico por Sistema Tridiagonal
void calcularSplineCubicoNatural() {
  nNodos = 0;
  // Si la bola se apoyó lejos del primer punto (> 5 mm), añadirla como nodo inicial
  if (bolaDetectada) {
    float distInicio = hypot(posInicialBola.x - puntosRegistrados[0].x, posInicialBola.y - puntosRegistrados[0].y);
    if (distInicio >= sepaMin) {
      nodosSpline[nNodos++] = posInicialBola;
    }
  }
  for (int i = 0; i < totalPuntos; i++) {
    nodosSpline[nNodos++] = puntosRegistrados[i];
  }

  if (nNodos < 2) return;

  int n = nNodos - 1;
  hSegmento = tiempo / (float)n; // Paso temporal uniforme en segundos

  float alphaX[MAX_PUNTOS + 1], alphaY[MAX_PUNTOS + 1];
  float l[MAX_PUNTOS + 1], mu[MAX_PUNTOS + 1], zX[MAX_PUNTOS + 1], zY[MAX_PUNTOS + 1];

  for (int i = 1; i < n; i++) {
    alphaX[i] = (3.0 / hSegmento) * (nodosSpline[i + 1].x - 2.0 * nodosSpline[i].x + nodosSpline[i - 1].x);
    alphaY[i] = (3.0 / hSegmento) * (nodosSpline[i + 1].y - 2.0 * nodosSpline[i].y + nodosSpline[i - 1].y);
  }

  // Condiciones de frontera natural: M[0] = 0, M[n] = 0
  l[0] = 1.0; mu[0] = 0.0; zX[0] = 0.0; zY[0] = 0.0;

  for (int i = 1; i < n; i++) {
    l[i] = 4.0 * hSegmento - hSegmento * mu[i - 1];
    mu[i] = hSegmento / l[i];
    zX[i] = (alphaX[i] - hSegmento * zX[i - 1]) / l[i];
    zY[i] = (alphaY[i] - hSegmento * zY[i - 1]) / l[i];
  }

  l[n] = 1.0; zX[n] = 0.0; zY[n] = 0.0;
  Mx[n] = 0.0; My[n] = 0.0;

  // Sustitución hacia atrás (Algoritmo de Thomas)
  for (int j = n - 1; j >= 0; j--) {
    Mx[j] = zX[j] - mu[j] * Mx[j + 1];
    My[j] = zY[j] - mu[j] * My[j + 1];
  }
}

// Evalúa posición y aceleración en el tiempo real
void evaluarSplineYDinamica(float tSeg, float &x, float &y, float &ax_cm_s2, float &ay_cm_s2) {
  int n = nNodos - 1;
  int i = (int)(tSeg / hSegmento);
  if (i >= n) i = n - 1;
  if (i < 0) i = 0;

  float dt = tSeg - i * hSegmento;
  float h = hSegmento;

  // Coeficientes del polinomio cúbico P_i(dt)
  float a_x = nodosSpline[i].x;
  float b_x = (nodosSpline[i + 1].x - nodosSpline[i].x) / h - (h / 3.0) * (2.0 * Mx[i] + Mx[i + 1]);
  float c_x = Mx[i];
  float d_x = (Mx[i + 1] - Mx[i]) / (3.0 * h);

  float a_y = nodosSpline[i].y;
  float b_y = (nodosSpline[i + 1].y - nodosSpline[i].y) / h - (h / 3.0) * (2.0 * My[i] + My[i + 1]);
  float c_y = My[i];
  float d_y = (My[i + 1] - My[i]) / (3.0 * h);

  // Posición S(t) acotada a los límites físicos del plato
  x = constrain(a_x + b_x * dt + c_x * dt * dt + d_x * dt * dt * dt, -largoPlato / 2.0, largoPlato / 2.0);
  y = constrain(a_y + b_y * dt + c_y * dt * dt + d_y * dt * dt * dt, -anchoPlato / 2.0, anchoPlato / 2.0);

  // Segunda derivada S''(t) = aceleración lineal en cm/s^2
  ax_cm_s2 = 2.0 * c_x + 6.0 * d_x * dt;
  ay_cm_s2 = 2.0 * c_y + 6.0 * d_y * dt;
}

void loop() {
  unsigned long tiempoActual = millis();

  //PULSADOR 1: Iniciar / Finalizar Registro
  if (digitalRead(BTN_REGISTRO) == LOW && (tiempoActual - ultimoDebounce1) > DEBOUNCE_DELAY) {
    ultimoDebounce1 = tiempoActual;
    if (estadoActual == ESPERANDO_INICIO || estadoActual == ANIMACION_FINALIZADA) {
      estadoActual = REGISTRANDO_PUNTOS;
      totalPuntos = 0;
      bolaDetectada = false;
      Serial.println("CMD:INICIO_REGISTRO");
    } else if (estadoActual == REGISTRANDO_PUNTOS) {
      if (totalPuntos >= 2) {
        estadoActual = ESPERANDO_BOLA;
        firstRead = true;
        Serial.println("CMD:FIN_REGISTRO");
        Serial.printf("Puntos registrados: %d. Apoye la esfera en su posicion inicial...\n", totalPuntos);
      } else {
        Serial.println("ERROR: Registre al menos 2 puntos antes de finalizar.");
      }
    }
  }

  //PULSADOR 2: Iniciar Animación Única
  if (digitalRead(BTN_ANIMACION) == LOW && (tiempoActual - ultimoDebounce2) > DEBOUNCE_DELAY) {
    ultimoDebounce2 = tiempoActual;
    if ((estadoActual == ESPERANDO_BOLA || estadoActual == ANIMACION_FINALIZADA) && totalPuntos >= 2) {
      calcularSplineCubicoNatural();
      estadoActual = ANIMACION_EN_CURSO;
      tiempoInicioAnim = millis();
      Serial.println("CMD:INICIO_ANIMACION_UNICA");
    }
  }

  //Máquina de Estados
  if (estadoActual == REGISTRANDO_PUNTOS) {
    int xCoord, yCoord;
    if (leerTactil(xCoord, yCoord)) {
      float cmX = map(xCoord, 150, 3730, -largoPlato / 2.0, largoPlato / 2.0);
      float cmY = map(yCoord, 460, 3440, -anchoPlato / 2.0, anchoPlato / 2.0);

      if (firstRead) { filteredX = cmX; filteredY = cmY; firstRead = false; }
      else { filteredX = alphaEMA * cmX + (1.0 - alphaEMA) * filteredX; filteredY = alphaEMA * cmY + (1.0 - alphaEMA) * filteredY; }

      if (totalPuntos < MAX_PUNTOS && validarDistanciaMinima(filteredX, filteredY)) {
        puntosRegistrados[totalPuntos].x = filteredX;
        puntosRegistrados[totalPuntos].y = filteredY;
        totalPuntos++;
        Serial.printf("PUNTO:%d,%.2f,%.2f\n", totalPuntos, filteredX, filteredY);
        delay(250);
      }
    } else {
      firstRead = true;
    }
  }
  else if (estadoActual == ESPERANDO_BOLA) {
    int xCoord, yCoord;
    if (leerTactil(xCoord, yCoord)) {
      float cmX = map(xCoord, 150, 3730, -largoPlato / 2.0, largoPlato / 2.0);
      float cmY = map(yCoord, 460, 3440, -anchoPlato / 2.0, anchoPlato / 2.0);

      if (firstRead) { filteredX = cmX; filteredY = cmY; firstRead = false; }
      else { filteredX = alphaEMA * cmX + (1.0 - alphaEMA) * filteredX; filteredY = alphaEMA * cmY + (1.0 - alphaEMA) * filteredY; }

      posInicialBola.x = filteredX;
      posInicialBola.y = filteredY;
      if (!bolaDetectada) {
        bolaDetectada = true;
        Serial.printf("BOLA_INICIAL:%.2f,%.2f\n", posInicialBola.x, posInicialBola.y);
      }
    }
  }
  else if (estadoActual == ANIMACION_EN_CURSO) {
    float tSeg = (millis() - tiempoInicioAnim) / 1000.0;
    bool terminado = false;

    if (tSeg >= tiempo) {
      tSeg = tiempo;
      terminado = true;
    }

    float x, y, ax_lin, ay_lin;
    evaluarSplineYDinamica(tSeg, x, y, ax_lin, ay_lin);

    // Modelo dinámico: d2x/dt2 = -(5/7)*g*sin(alpha) => alpha = -asin((7/5)*ax / g)
    // Con base en 0°, signo positivo/negativo según dirección de inclinación necesaria
    float sinAlpha = constrain(-(7.0 / 5.0) * (ax_lin / gravedad), -0.2588, 0.2588); // sin(15°) = 0.2588
    float sinBeta  = constrain(-(7.0 / 5.0) * (ay_lin / gravedad), -0.2588, 0.2588);

    float anguloX_deg = degrees(asin(sinAlpha));
    float anguloY_deg = degrees(asin(sinBeta));

    // En reposo final los ángulos vuelven a 0° (nivelado)
    if (terminado) {
      anguloX_deg = 0.0;
      anguloY_deg = 0.0;
    }

    // Tiempo, Coordenadas y Ángulos en monitor Serial
    Serial.printf("ANIM:%.3f,%.2f,%.2f,%.2f,%.2f\n", tSeg, x, y, anguloX_deg, anguloY_deg);

    if (terminado) {
      estadoActual = ANIMACION_FINALIZADA;
      Serial.println("ANIMACION COMPLETA");
    }

    delay(20);
  }
}