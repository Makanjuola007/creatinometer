#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// Pin definitions
#define S0 6
#define S1 7
#define S2 8
#define S3 9
#define sensorOut A3
#define PELTIER_PIN 3    // PWM pin for Peltier control
#define FAN_PIN 2        // Fan control
#define BUTTON_PIN 10    // Test button
#define LED_PIN 5        // Status LED

// LCD setup (address 0x27 is common, adjust if needed)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Color frequency variables
long redFreq_30s = 0;
long greenFreq_30s = 0;
long blueFreq_30s = 0;

long redFreq_90s = 0;
long greenFreq_90s = 0;
long blueFreq_90s = 0;

// User selection variables
int selectedAge = 18;
int selectedGender = 0; // 0 = Female, 1 = Male
unsigned long buttonPressStartTime = 0;
const int longPressDuration = 2000; // 2 seconds

// Calibration structure for better organization
struct CreatinineRange {
  long redMin, redMax;
  long greenMin, greenMax;
  long blueMin, blueMax;
  int creatinineValue;
};

// Improved calibration table - more organized and extensible
CreatinineRange calibrationTable[] = {
  // Normal range (50-90 µmol/L)
  {24, 25, 25, 26, 29, 30, 78},
  
  // High normal range (174 µmol/L - specific values)
  {24, 26, 26, 28, 29, 31, 174},
  
  // Elevated range (201 µmol/L)
  {26, 28, 30, 31, 36, 38, 201},
  
  // Moderately elevated range (278 µmol/L)
  {25, 27, 27, 29, 31, 32, 278},
  
  // Very low/error range (2 µmol/L - likely calibration liquid)
  {24, 26, 25, 27, 30, 32, 650}
};

const int calibrationTableSize = sizeof(calibrationTable) / sizeof(CreatinineRange);

// ===== FUNCTION DECLARATIONS =====
void readColorFrequenciesWithCountdown(int durationSeconds);
int detectCreatinineLevel();
double calculateEGFR(int creatinineLevel_uMol, int age, int gender);
void displaySystemInfo();
void performSystemCheck();

// ================== SETUP ==================
void setup() {
  pinMode(S0, OUTPUT);
  pinMode(S1, OUTPUT);
  pinMode(S2, OUTPUT);
  pinMode(S3, OUTPUT);
  pinMode(sensorOut, INPUT);
  pinMode(PELTIER_PIN, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);

  // Initialize peripherals
  Serial.begin(9600);
  Wire.begin();
  lcd.init();
  lcd.backlight();

  // Set frequency scaling to 20%
  digitalWrite(S0, HIGH);
  digitalWrite(S1, LOW);

  // Initial state - everything off
  analogWrite(PELTIER_PIN, 0); // Use analogWrite for better control
  digitalWrite(FAN_PIN, LOW);
  digitalWrite(LED_PIN, HIGH); // LED on = ready

  // Display startup message
  lcd.setCursor(0, 0);
  lcd.print("Creatinine");
  lcd.setCursor(0, 1);
  lcd.print("Analyzer v2.0");

  Serial.println(F("=== Creatinine Analyzer v2.0 ==="));
  Serial.println(F("Performing system check..."));
  
  performSystemCheck();
  
  Serial.println(F("System ready..."));
  delay(2000);
}

// ================== LOOP ==================
void loop() {
  static enum State { READY, AGE_SELECTION, GENDER_SELECTION, READING_30S, READING_90S, DISPLAY_RESULT, SYSTEM_INFO } state = READY;
  static int buttonState;
  static int lastButtonState = HIGH;
  static unsigned long lastInfoDisplay = 0;

  buttonState = digitalRead(BUTTON_PIN);

  // Debounce logic
  if (buttonState != lastButtonState) {
    delay(50);
    buttonState = digitalRead(BUTTON_PIN);
  }

  // State Machine Logic
  switch (state) {
    case READY:
      lcd.setCursor(0, 0);
      lcd.print("Ready for Sample");
      lcd.setCursor(0, 1);
      lcd.print("Press to Start  ");
      digitalWrite(LED_PIN, LOW); // LED on

      // Show system info every 30 seconds when idle
      if (millis() - lastInfoDisplay > 30000) {
        state = SYSTEM_INFO;
        lastInfoDisplay = millis();
      }

      if (buttonState == LOW && lastButtonState == HIGH) { // Button short press
        state = AGE_SELECTION;
        selectedAge = 18; // Reset age to start
        selectedGender = 0; // Reset gender to female
        lcd.clear();
        Serial.println("Starting new test...");

        // Wait for button release before proceeding to age selection
        while (digitalRead(BUTTON_PIN) == LOW) {
          delay(50);
        }
        delay(100); // Additional debounce delay
      }
      break;

    case SYSTEM_INFO:
      displaySystemInfo();
      delay(3000);
      state = READY;
      lcd.clear();
      break;

    case AGE_SELECTION:
      lcd.setCursor(0, 0);
      lcd.print("Select Age:     ");
      lcd.setCursor(0, 1);
      lcd.print(selectedAge);
      lcd.print(" years        ");

      if (buttonState == LOW && lastButtonState == HIGH) {
        buttonPressStartTime = millis();
      }

      if (buttonState == LOW && lastButtonState == LOW) {
        if (millis() - buttonPressStartTime > longPressDuration) {
          Serial.print("Age confirmed: ");
          Serial.println(selectedAge);
          lcd.clear();
          state = GENDER_SELECTION;

          while (digitalRead(BUTTON_PIN) == LOW) {
            delay(50);
          }
          delay(100);
        }
      }

      if (buttonState == HIGH && lastButtonState == LOW) {
        if (millis() - buttonPressStartTime < longPressDuration) {
          selectedAge++;
          if (selectedAge > 120) { // Extended age range
            selectedAge = 18;
          }
          Serial.print("Age changed to: ");
          Serial.println(selectedAge);
        }
      }
      break;

    case GENDER_SELECTION:
      lcd.setCursor(0, 0);
      lcd.print("Select Gender:  ");
      lcd.setCursor(0, 1);
      if (selectedGender == 0) {
        lcd.print("Female          ");
      } else {
        lcd.print("Male            ");
      }

      if (buttonState == LOW && lastButtonState == HIGH) {
        buttonPressStartTime = millis();
      }

      if (buttonState == LOW && lastButtonState == LOW) {
        if (millis() - buttonPressStartTime > longPressDuration) {
          Serial.print("Gender confirmed: ");
          Serial.println(selectedGender == 0 ? "Female" : "Male");
          lcd.clear();
          state = READING_30S;
          digitalWrite(LED_PIN, HIGH); // LED off during measurement

          while (digitalRead(BUTTON_PIN) == LOW) {
            delay(50);
          }
          delay(100);
        }
      }

      if (buttonState == HIGH && lastButtonState == LOW) {
        if (millis() - buttonPressStartTime < longPressDuration) {
          selectedGender = 1 - selectedGender;
          Serial.print("Gender changed to: ");
          Serial.println(selectedGender == 0 ? "Female" : "Male");
        }
      }
      break;

    case READING_30S:
      Serial.println("Starting 30-second reading...");
      readColorFrequenciesWithCountdown(30);
      state = READING_90S;
      break;

    case READING_90S:
      Serial.println("Starting 90-second reading...");
      readColorFrequenciesWithCountdown(90); // Changed from 120 to 90 as intended
      state = DISPLAY_RESULT;
      break;

    case DISPLAY_RESULT: {
        int creatinineLevel_uMol = detectCreatinineLevel();
        double egfrValue = calculateEGFR(creatinineLevel_uMol, selectedAge, selectedGender);

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Creat: ");
        if (creatinineLevel_uMol > 0) {
          lcd.print(creatinineLevel_uMol);
          lcd.print(" uMol/L");
        } else {
          lcd.print("Unknown");
        }

        lcd.setCursor(0, 1);
        lcd.print("eGFR: ");
        if (egfrValue > 0) {
          lcd.print(egfrValue, 0);
        } else {
          lcd.print("N/A");
        }
        lcd.print(" mL/min");

        // Print detailed results to serial
        Serial.println("=== TEST RESULTS ===");
        Serial.print("Age: "); Serial.print(selectedAge); Serial.println(" years");
        Serial.print("Gender: "); Serial.println(selectedGender == 0 ? "Female" : "Male");
        Serial.print("30s RGB: R="); Serial.print(redFreq_30s);
        Serial.print(" G="); Serial.print(greenFreq_30s);
        Serial.print(" B="); Serial.println(blueFreq_30s);
        Serial.print("90s RGB: R="); Serial.print(redFreq_90s);
        Serial.print(" G="); Serial.print(greenFreq_90s);
        Serial.print(" B="); Serial.println(blueFreq_90s);
        Serial.print("Creatinine: "); Serial.print(creatinineLevel_uMol); Serial.println(" µmol/L");
        Serial.print("eGFR: "); Serial.print(egfrValue, 1); Serial.println(" mL/min/1.73m²");
        Serial.println("==================");

        digitalWrite(LED_PIN, LOW); // LED on to show test is complete

        // Wait for button press to start new test
        while (digitalRead(BUTTON_PIN) == HIGH) {
          delay(100);
        }

        delay(200);
        while (digitalRead(BUTTON_PIN) == LOW) {
          delay(100);
        }

        state = READY;
        lcd.clear();
        Serial.println("Ready for new test...");
        break;
      }
  }

  lastButtonState = buttonState;
}

// ================== FUNCTIONS ==================

void performSystemCheck() {
  Serial.println("Checking LCD...");
  lcd.setCursor(0, 0);
  lcd.print("System Check...");
  delay(500);
  
  Serial.println("Checking color sensor...");
  // Test color sensor by taking a quick reading
  digitalWrite(S2, LOW);
  digitalWrite(S3, LOW);
  long testFreq = pulseIn(sensorOut, LOW, 1000000); // 1 second timeout
  
  if (testFreq > 0) {
    Serial.println("Color sensor OK");
    lcd.setCursor(0, 1);
    lcd.print("Sensor OK");
  } else {
    Serial.println("Color sensor ERROR");
    lcd.setCursor(0, 1);
    lcd.print("Sensor ERROR");
  }
  
  delay(1000);
}

void displaySystemInfo() {
  lcd.setCursor(0, 0);
  lcd.print("Calibrations:");
  lcd.setCursor(0, 1);
  lcd.print(calibrationTableSize);
  lcd.print(" ranges loaded");
  
  Serial.print("System info - Calibration ranges: ");
  Serial.println(calibrationTableSize);
}

void readColorFrequenciesWithCountdown(int durationSeconds) {
  long sumRed = 0, sumGreen = 0, sumBlue = 0;
  unsigned long startTime = millis();
  unsigned long lastSecond = 0;
  int sampleCount = 0;
  int remainingTime = durationSeconds;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Reading ");
  lcd.print(durationSeconds);
  lcd.print("s...");

  while (millis() - startTime < (unsigned long)durationSeconds * 1000) {
    // Update countdown every second
    unsigned long currentTime = millis() - startTime;
    if (currentTime / 1000 > lastSecond) {
      lastSecond = currentTime / 1000;
      remainingTime = durationSeconds - lastSecond;

      lcd.setCursor(0, 1);
      lcd.print("Time left: ");
      lcd.print(remainingTime);
      lcd.print("s   ");

      Serial.print("Reading... ");
      Serial.print(remainingTime);
      Serial.println("s remaining");
    }

    // Take color readings with timeout protection
    digitalWrite(S2, LOW);
    digitalWrite(S3, LOW);
    long redReading = pulseIn(sensorOut, LOW, 100000); // 100ms timeout
    if (redReading > 0) sumRed += redReading;

    digitalWrite(S2, HIGH);
    digitalWrite(S3, HIGH);
    long greenReading = pulseIn(sensorOut, LOW, 100000);
    if (greenReading > 0) sumGreen += greenReading;

    digitalWrite(S2, LOW);
    digitalWrite(S3, HIGH);
    long blueReading = pulseIn(sensorOut, LOW, 100000);
    if (blueReading > 0) sumBlue += blueReading;

    sampleCount++;
    delay(10);
  }

  // Store averaged results
  if (sampleCount > 0) {
    if (durationSeconds == 30) {
      redFreq_30s = sumRed / sampleCount;
      greenFreq_30s = sumGreen / sampleCount;
      blueFreq_30s = sumBlue / sampleCount;
      Serial.print("30s averages - R="); Serial.print(redFreq_30s);
      Serial.print(" G="); Serial.print(greenFreq_30s);
      Serial.print(" B="); Serial.println(blueFreq_30s);
    } else if (durationSeconds == 90) {
      redFreq_90s = sumRed / sampleCount;
      greenFreq_90s = sumGreen / sampleCount;
      blueFreq_90s = sumBlue / sampleCount;
      Serial.print("90s averages - R="); Serial.print(redFreq_90s);
      Serial.print(" G="); Serial.print(greenFreq_90s);
      Serial.print(" B="); Serial.println(blueFreq_90s);
    }
  }

  lcd.setCursor(0, 1);
  lcd.print("Complete!       ");
  delay(1000);
}

int detectCreatinineLevel() {
  // Use the structured calibration table
  for (int i = 0; i < calibrationTableSize; i++) {
    CreatinineRange range = calibrationTable[i];
    
    if (redFreq_90s >= range.redMin && redFreq_90s <= range.redMax &&
        greenFreq_90s >= range.greenMin && greenFreq_90s <= range.greenMax &&
        blueFreq_90s >= range.blueMin && blueFreq_90s <= range.blueMax) {
      
      Serial.print("Matched calibration range ");
      Serial.print(i);
      Serial.print(": ");
      Serial.println(range.creatinineValue);
      
      return range.creatinineValue;
    }
  }

  Serial.println("No calibration match found for RGB values:");
  Serial.print("R="); Serial.print(redFreq_90s);
  Serial.print(" G="); Serial.print(greenFreq_90s);
  Serial.print(" B="); Serial.println(blueFreq_90s);
  
  return 0; // Unknown
}

double calculateEGFR(int creatinineLevel_uMol, int age, int gender) {
  if (creatinineLevel_uMol <= 0) {
    Serial.println("Invalid creatinine level for eGFR calculation");
    return 0;
  }

  // Convert µmol/L to mg/dL for the eGFR formula
  double scr_mg_dL = (double)creatinineLevel_uMol / 88.4;

  // CKD-EPI 2009 equation parameters based on gender
  double kappa, alpha, genderMultiplier;

  if (gender == 0) { // Female
    kappa = 0.7;
    alpha = -0.329;
    genderMultiplier = 1.018;
  } else { // Male
    kappa = 0.9;
    alpha = -0.411;
    genderMultiplier = 1.0;
  }

  // CKD-EPI 2009 eGFR calculation
  double egfr = 141 * pow(min(scr_mg_dL / kappa, 1.0), alpha) *
                pow(max(scr_mg_dL / kappa, 1.0), -1.209) *
                pow(0.993, age) * genderMultiplier;

  Serial.print("eGFR calculation: Scr=");
  Serial.print(scr_mg_dL, 2);
  Serial.print(" mg/dL, Age=");
  Serial.print(age);
  Serial.print(", Gender=");
  Serial.print(gender == 0 ? "F" : "M");
  Serial.print(" -> eGFR=");
  Serial.println(egfr, 1);

  return egfr;
}
