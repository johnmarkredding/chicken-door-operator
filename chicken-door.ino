/*
  Chicken Coop Door — HomeSpan 3-position timed
  Board : ESP32 DevKit V1 (ESP-WROOM-32)
  Lib   : HomeSpan (install via Arduino Library Manager)

  Positions
    0%  = closed
    50% = run area (fenced, no top)
   100% = free range (full yard)

  Timing constants (ms) — tune these first!
  At MOTOR_SPEED 140/255 (~55%) the actuator runs
  at ~55% of no-load speed (0.2 in/s → ~0.11 in/s).
  Full 8" stroke ≈ 72 s  →  half stroke ≈ 36 s.
  These are conservative starting values.
*/

#include <HomeSpan.h>

// ── Pin assignments ──────────────────────────────────────
#define RPWM         4   // IBT-2 RPWM  (extend)
#define LPWM         5   // IBT-2 LPWM  (retract)
#define R_EN         6   // IBT-2 R_EN
#define L_EN         7   // IBT-2 L_EN

// ── Tuning constants ─────────────────────────────────────
#define MOTOR_SPEED       140    // 0-255  (140 ≈ 55%)
#define TIME_CLOSED_HALF  36000  // ms  closed → half
#define TIME_HALF_OPEN    36000  // ms  half → fully open
#define TIME_OPEN_HALF    36000  // ms  open → half
#define TIME_HALF_CLOSED  36000  // ms  half → closed

// ── Shared state ─────────────────────────────────────────
// 0 = closed | 50 = half-open | 100 = fully open
int currentPos = 0;
bool moving = false;

// ── Motor helpers ─────────────────────────────────────────
void motorExtend()  { analogWrite(RPWM, MOTOR_SPEED); analogWrite(LPWM, 0); }
void motorRetract() { analogWrite(RPWM, 0); analogWrite(LPWM, MOTOR_SPEED); }
void motorStop()    { analogWrite(RPWM, 0); analogWrite(LPWM, 0); }

// ── Move to position ──────────────────────────────────────
void goToPosition(int target) {
  if (target == currentPos || moving) return;
  moving = true;

  Serial.print("Moving: "); Serial.print(currentPos);
  Serial.print(" → "); Serial.println(target);

  if (target == 50 && currentPos == 0) {
    motorExtend(); delay(TIME_CLOSED_HALF); motorStop();
  } else if (target == 100 && currentPos == 50) {
    motorExtend(); delay(TIME_HALF_OPEN); motorStop();
  } else if (target == 100 && currentPos == 0) {
    // closed → open: run both halves sequentially
    motorExtend(); delay(TIME_CLOSED_HALF + TIME_HALF_OPEN); motorStop();
  } else if (target == 50 && currentPos == 100) {
    motorRetract(); delay(TIME_OPEN_HALF); motorStop();
  } else if (target == 0 && currentPos == 50) {
    motorRetract(); delay(TIME_HALF_CLOSED); motorStop();
  } else if (target == 0 && currentPos == 100) {
    // open → closed: run both halves sequentially
    motorRetract(); delay(TIME_OPEN_HALF + TIME_HALF_CLOSED); motorStop();
  }

  currentPos = target;
  moving = false;
  Serial.print("Arrived at position: "); Serial.println(currentPos);
}

// ── Accessory 1: Main door (closed ↔ fully open) ──────────
struct ChickenDoor : Service::GarageDoorOpener {
  SpanCharacteristic *current, *target;

  ChickenDoor() {
    current = new Characteristic::CurrentDoorState(1);  // 1=closed
    target  = new Characteristic::TargetDoorState(1);
  }

  boolean update() override {
    int t = target->getNewVal();
    if (t == 0) {             // open requested
      current->setVal(2);     // opening
      goToPosition(100);
      current->setVal(0);     // open
    } else {                   // close requested
      current->setVal(3);     // closing
      goToPosition(0);
      current->setVal(1);     // closed
    }
    return true;
  }
};

// ── Accessory 2: Run Area switch (half-open toggle) ────────
struct RunAreaSwitch : Service::Switch {
  SpanCharacteristic *power;

  RunAreaSwitch() {
    power = new Characteristic::On(false);
  }

  boolean update() override {
    goToPosition(power->getNewVal() ? 50 : 0);
    return true;
  }
};

// ── Setup ─────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  Serial.println("Chicken door booting...");

  pinMode(RPWM, OUTPUT); pinMode(LPWM, OUTPUT);
  pinMode(R_EN, OUTPUT); pinMode(L_EN, OUTPUT);
  digitalWrite(R_EN, HIGH); digitalWrite(L_EN, HIGH);

  // Retract fully to known closed position on boot
  Serial.println("Homing to closed...");
  motorRetract();
  delay(TIME_OPEN_HALF + TIME_HALF_CLOSED + 3000); // full stroke + buffer
  motorStop();
  currentPos = 0;
  Serial.println("Homed. Ready.");

  HomeSpan.begin(Category::GarageDoors, "Chicken Coop");

  new SpanAccessory();
    new Service::AccessoryInformation();
      new Characteristic::Name("Chicken Door");
      new Characteristic::Manufacturer("DIY");
      new Characteristic::SerialNumber("001");
      new Characteristic::Model("Timed 3-pos v1");
      new Characteristic::FirmwareRevision("1.0");
      new Characteristic::Identify();
    new ChickenDoor();

  new SpanAccessory();
    new Service::AccessoryInformation();
      new Characteristic::Name("Run Area");
      new Characteristic::Manufacturer("DIY");
      new Characteristic::SerialNumber("002");
      new Characteristic::Model("Half Switch v1");
      new Characteristic::FirmwareRevision("1.0");
      new Characteristic::Identify();
    new RunAreaSwitch();
}

void loop() {
  HomeSpan.poll();
}