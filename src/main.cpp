#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <ESP32Servo.h>

// -------- LCD I2C 16x2 --------
LiquidCrystal_I2C lcd(0x27, 16, 2);

// -------- LM35 --------
// Pin ADC1 (solo entrada). Salida del LM35: 10 mV por cada °C
const uint8_t LM35_PIN = 34;
const uint8_t MUESTRAS_ADC = 16;   // promedio para reducir ruido

// -------- SERVOMOTOR --------
const uint8_t SERVO_PIN = 26;
Servo servoMotor;

int anguloServo = 180;

float TR = 40; //temperatura de referencia, el objetivo 
float KP = 10; //ganancia proporcional en porcentaje a los centigrados 
int thetaMin = 180; //angulo a 0% de potencia 
int thetaMax = 0; //angulo a 100% de potencia
float potenciaU = 0;
enum Modo { NORMAL, EDITAR_TR, EDITAR_KP };
Modo modo = NORMAL;





// -------- KEYPAD 4x4 --------
const byte FILAS = 4;
const byte COLUMNAS = 4;

char teclas[FILAS][COLUMNAS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

byte pinesFilas[FILAS] = {32, 14, 16, 17};
byte pinesColumnas[COLUMNAS] = {18, 19, 23, 25};

Keypad teclado = Keypad(
  makeKeymap(teclas),
  pinesFilas,
  pinesColumnas,
  FILAS,
  COLUMNAS
);

// -------- ENTRADA NUMERICA --------
String entrada = "";
const size_t MAX_CARACTERES = 5;

// -------- SENSOR --------
unsigned long ultimoMuestreo = 0;
const unsigned long INTERVALO_SENSOR_MS = 1000;

float temperaturaC = NAN;

// -------- LEER LM35 --------
float leerTemperaturaLM35() {

  uint32_t sumaMilivolts = 0;

  for (uint8_t i = 0; i < MUESTRAS_ADC; i++) {
    sumaMilivolts += analogReadMilliVolts(LM35_PIN);
    delay(2);
  }

  float milivolts = sumaMilivolts / (float)MUESTRAS_ADC;

  // LM35: 10 mV/°C
  float temperatura = milivolts / 10.0;

  // Lectura fuera del rango razonable del LM35 (-55 a 150 °C)
  if (temperatura < -55.0 || temperatura > 150.0) {
    return NAN;
  }

  return temperatura;
}

// -------- ACTUALIZAR LCD --------
void actualizarLCD() {

  // Linea 1: temperatura
  lcd.setCursor(0, 0);

  if (isnan(temperaturaC)) {
    lcd.print("Temp: --.- C    ");
  } else {
    char tempTexto[17];

    snprintf(tempTexto, sizeof(tempTexto),
             "Temp: %5.1f C", temperaturaC);

    lcd.print(tempTexto);

    int longitud = strlen(tempTexto);

    while (longitud++ < 16) {
      lcd.print(' ');
    }
  }

  // Linea 2: angulo introducido
  char buf[24], linea[17];
  if (modo == EDITAR_TR)      snprintf(buf, sizeof(buf), "Nuevo TR: %s", entrada.c_str());
  else if (modo == EDITAR_KP) snprintf(buf, sizeof(buf), "Nuevo KP: %s", entrada.c_str());
  else snprintf(buf, sizeof(buf), "R%.0f K%.1f U%.0f%%", TR, KP, potenciaU);
  snprintf(linea, sizeof(linea), "%-16.16s", buf);   // rellena a 16 caracteres
  lcd.setCursor(0, 1);
  lcd.print(linea);
}

// -------- CONFIRMAR VALORES --------
void confirmarEntrada() {
  if (modo == NORMAL || entrada.length() == 0) return;
  float valor = entrada.toFloat();

  if (modo == EDITAR_TR && valor >= 0 && valor <= 150) TR = valor;
  else if (modo == EDITAR_KP && valor > 0 && valor <= 100) KP = valor;

  modo = NORMAL;
  entrada = "";
}

// -------- CONFIGURACION --------
void setup() {

  Serial.begin(115200);

  // LCD
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  // LM35 (ADC)
  analogReadResolution(12);
  analogSetPinAttenuation(LM35_PIN, ADC_11db);  // rango ~0-3.3 V

  // Servomotor
  servoMotor.setPeriodHertz(50);
  servoMotor.attach(SERVO_PIN, 500, 2400);

  servoMotor.write(anguloServo);

  lcd.setCursor(0, 0);
  lcd.print("Sistema iniciado");

  lcd.setCursor(0, 1);
  lcd.print("Servo en 0 gr");

  delay(1500);

  // Primera lectura
  temperaturaC = leerTemperaturaLM35();

  if (isnan(temperaturaC)) {
    Serial.println("Error: LM35 fuera de rango o no detectado");
  }
  
  
  actualizarLCD();
}

// -------- PROGRAMA PRINCIPAL --------
void loop() {

  // Actualizar temperatura cada segundo
  unsigned long ahora = millis();

  if (ahora - ultimoMuestreo >= INTERVALO_SENSOR_MS) {

    ultimoMuestreo = ahora;

    float nuevaTemperatura = leerTemperaturaLM35();

    if (isnan(nuevaTemperatura)) {

      temperaturaC = NAN;
      Serial.println("Error de lectura LM35");

    } else {

      temperaturaC = nuevaTemperatura;

      Serial.print("Temperatura: ");
      Serial.print(temperaturaC, 1);
      Serial.println(" C");
    }

    if (isnan(temperaturaC)) {
    anguloServo = thetaMin;              // falla: calefactor apagado
    } else {
  float e = TR - temperaturaC;
  float u = constrain(KP * e, 0, 100);
  potenciaU = u;
  float theta = thetaMin + (u / 100.0) * (thetaMax - thetaMin);
  anguloServo = (int)theta;
  }
servoMotor.write(anguloServo);


    actualizarLCD();
  }

  
  



  // Leer teclado
  char tecla = teclado.getKey();
  if (tecla == NO_KEY) return;

  if (tecla == 'A')      { modo = EDITAR_TR; entrada = ""; }
  else if (tecla == 'B') { modo = EDITAR_KP; entrada = ""; }
  else if (tecla == 'C') { modo = NORMAL;    entrada = ""; }
  else if (tecla == '*') {
  if (modo != NORMAL && entrada.indexOf('.') < 0 && entrada.length() < MAX_CARACTERES)
    entrada += '.';
  }
  else if (tecla == '#') confirmarEntrada();
  else if (tecla >= '0' && tecla <= '9') {
  if (modo != NORMAL && entrada.length() < MAX_CARACTERES)
    entrada += tecla;
  }
  actualizarLCD();

}