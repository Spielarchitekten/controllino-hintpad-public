/*
   Serial and pin listener functions
   debounces button/trigger inputs

   internal function call codes:
   - 999: reset/report input pin states

   serial-only commands (Ethernet models):
   - <NETINFO>   print IP / Hintpad settings
   - <NETRESET>  reset network settings to DHCP

*/

#include <Arduino.h>

boolean newData = false;
int sArduPin, sPinValue, sPinDuration;  // stores incoming integers from serial connection
char receivedChars[32];                 // stores the whole message coming from Hintpad
int inMessage [] = { 0 , 0 , 0 };       // stores single values of a message coming from Hintpad
String sendStrg;
int btnCounter = 0;

String typeOf(String a) {
  String theStr = "string";
  return theStr;
}
String typeOf(int a)   {
  String theStr = "int";
  return theStr;
}
String typeOf(char* a) {
  String theStr = "char";
  return theStr;
}

// writes the label printed on the device (e.g. "A3", "I17", "IN0") for input i
void inputLabel(int i, char* out) {
  sprintf(out, "A%d", i); // default

  if (CMODL == 1) { // MINI
    if (i == 6) strcpy(out, "IN0");
    if (i == 7) strcpy(out, "IN1");
  }

  if (CMODL == 2) { // MAXI
    if (i == 10) strcpy(out, "IN0");
    if (i == 11) strcpy(out, "IN1");
  }

  if (CMODL == 3) { // MEGA
    if (i >= 16 && i <= 18) sprintf(out, "I%d", i);
    if (i == 19) strcpy(out, "IN0");
    if (i == 20) strcpy(out, "IN1");
  }
}

// reads input i, incl. analog mapping on the MINI
int readInput(int i) {
  int val = digitalRead(inputA[i]);

  // ANALOG INPUT MAPPING
  // when using MINI, read A4 and A5 (analog only!) again
  // and convert them to digital HIGH/LOW values, using a threshold
  if (CMODL == 1) {
    if  (i >= 4 && i <= 5) {
      int aInput  = analogRead (inputA[i]) ; // temporarily store the analog input value
      int aThreshold = 700; // the HIGH/LOW treshold of the analog pin
      val = (aInput >= aThreshold) ? HIGH : LOW;
    }
  }
  return val;
}

void reportInputs() {
  for (int i = 0; i < iocount3; i++) {
    inputVal[i] = readInput(i);

    char label[6];
    inputLabel(i, label);
    String serString = "[";
    serString += label;
    serString += (inputVal[i] == HIGH) ? ",1]" : ",0]";

    Serial.println(serString);
  }
  ethReportAll(); // same states via Ethernet (see ethfunc.h)
}

void showParsedData() {
  if (receivedChars[0] != 0) {
    Serial.print("[");
    Serial.print(inMessage[0]); Serial.print(","); Serial.print(inMessage[1]); Serial.print(","); Serial.print(inMessage[2]);
    Serial.println("]");
    newData = false;
  }
}

void parseData (char *buf, int *theMessage) {
  // split the data into its parts using strtok
  char * strtokIndx; // this is used by strtok() as an index
  strtokIndx = strtok(buf, ",");  // get the first part

  String tmpStrtok = String(strtokIndx);

  if (tmpStrtok.indexOf("RESET CONTROLLINO") >= 0) {
    theMessage[0] = 999; // internal function call code for reset/report inputs
    theMessage[1] = 0;
    theMessage[2] = 0;
    newData = false;
    return;
  } else if (tmpStrtok.indexOf("A") < 0) {
    sArduPin = atoi (strtokIndx);     // convert to int
  } else {
    // on the MINI, digital outputs D6 and D7 are mapped to A4 and A5
    // i.e. if you want to turn on D6 you have to digitalWrite (A4, HIGH);
    // Hinpad already sends A4,A5 to switch D6,D7 but we cannot convert string to constant name
    // so we need to re-map the string here:
    (tmpStrtok == "A4") ? sArduPin = A4 : sArduPin = A5;
  }
  strtokIndx = strtok(NULL, ",");   // continue...
  sPinValue = atoi(strtokIndx);
  strtokIndx = strtok(NULL, ",");
  sPinDuration = atoi(strtokIndx);
  newData = false;
  theMessage[0] = sArduPin;
  theMessage[1] = sPinValue;
  theMessage[2] = sPinDuration;
}

void clearData () {
  for ( unsigned int i = 0; i < sizeof(receivedChars);  ++i )
    receivedChars[i] = (char)0;
}

// executes one command (content between < and >), from serial or Ethernet
void handleCommand(char *buf, bool fromSerial) {
  (void)fromSerial; // unused on the MINI
#ifdef ETH_ENABLED
  if (fromSerial && strstr(buf, "NETINFO")) {
    ethPrintInfo();
    return;
  }
  if (fromSerial && strstr(buf, "NETRESET")) {
    ethResetNetwork();
    return;
  }
#endif

  parseData (buf, &inMessage[0]);

  if (inMessage[0] == 999) {
    reportInputs();
    inMessage[0] = 0;
    inMessage[1] = 0;
    inMessage[2] = 0;
    return;
  }

  // find output-pin in arrays
  int outputPin = inMessage[0];
  int outputType = 0; // 0=None[default], 1=Digital, 2=Relay
  int newValue = inMessage[1];
  int posInArray = 0;

  // try to find the pin in the relay pin list
  for (int i = 0; i < iocount2; i++) {
    if (outputR[i] == outputPin) {
      outputType = 2; // it's a relay!
      posInArray = i;
    }
  }

  // also go through outputD even if we already have found a relay
  // ~~> on the MINI, D and R pins are the same
  for (int j = 0; j < iocount1; j++) {
    if (outputD[j] == outputPin) {
      outputType = 1; // it's a digital pin!
      posInArray = j;
    }
  }
  turnDR ( outputPin, newValue, outputType, posInArray ); // see swfunc.h
}

void listenSerial() {
  static boolean recvInProgress = false; // used to ignore inputs without start and end markers
  static byte ndx = 0;
  char startMarker = '<';
  char endMarker = '>';
  char rc;
  while (Serial.available() > 0 && newData == false) {
    rc = Serial.read();
    if (recvInProgress == true) {
      if (rc != endMarker) {
        receivedChars[ndx] = rc;
        ndx++;
        if (ndx >= 32) { // prevent overflow
          ndx = 31;
        }
      } else {
        receivedChars[ndx] = '\0'; // terminate the string
        recvInProgress = false;
        ndx = 0;
        newData = true;
        handleCommand(receivedChars, true);
        newData = false;
        clearData (); // we're done
      }
    } else if (rc == startMarker) {
      recvInProgress = true;
    }
  }
}

// ---------- interrupt inputs IN0 / IN1 ----------
// IN0/IN1 are the last two entries of inputA[] on every model and sit on
// hardware interrupt pins. In short-pulse mode (irqMode[k], off by default)
// their ISRs latch every edge, so a pulse shorter than one loop() pass
// (e.g. while an Ethernet request is being sent) is not lost. Debounce works
// as a lockout then: a change is reported right away, further changes
// within debounceTime[i] are treated as bounce.
// With irqMode off they behave exactly like all other inputs.

const int irqFirst = iocount3 - 2; // index of IN0 in inputA[]
volatile bool irqSawHigh[2];       // set by the ISR on every edge to HIGH
volatile bool irqSawLow[2];        // set by the ISR on every edge to LOW

void isrIn(int k) {
  if (digitalRead(inputA[irqFirst + k]) == HIGH) irqSawHigh[k] = true;
  else irqSawLow[k] = true;
}
void clearIrqLatch(int k) {
  noInterrupts();
  irqSawHigh[k] = irqSawLow[k] = false;
  interrupts();
}
void isrIn0() { isrIn(0); }
void isrIn1() { isrIn(1); }

void setupIrqInputs() {
  attachInterrupt(digitalPinToInterrupt(CONTROLLINO_IN0), isrIn0, CHANGE);
  attachInterrupt(digitalPinToInterrupt(CONTROLLINO_IN1), isrIn1, CHANGE);
}

// sends "[label,value]" via serial and Ethernet
void reportInput(int i, int value) {
  char label[6];
  inputLabel(i, label);
  String serString = "[";
  serString += label;
  serString += value ? ",1]" : ",0]";
  Serial.println(serString); // REPORT via serial
  ethReportInput(i, value);  // REPORT via Ethernet (see ethfunc.h)
  if (value) btnCounter += 1;
}

void listenIrqInput(int i) {
  int k = i - irqFirst;
  inputVal[i] = readInput(i);

  noInterrupts();
  bool sawHigh = irqSawHigh[k];
  bool sawLow  = irqSawLow[k];
  irqSawHigh[k] = irqSawLow[k] = false;
  interrupts();

  // lockout after the last report: edges in this time are bounce
  if (millis() - debounceMS[i] < debounceTime[i]) return;

  // a latched edge counts even if the pulse is already over;
  // the end of the pulse is then reported on one of the next passes
  if (isSent[i] == false && (sawHigh || inputVal[i] == HIGH)) {
    isSent[i] = true;
    debounceMS[i] = millis();
    reportInput(i, 1);
  } else if (isSent[i] == true && (sawLow || inputVal[i] == LOW)) {
    isSent[i] = false;
    debounceMS[i] = millis();
    reportInput(i, 0);
  }
}

void listenPins () {
  // listen for inputs on A0 - AX and send event string via serial (and Ethernet)
  for (int i = 0; i < iocount3; i++) {
    if (i >= irqFirst && irqMode[i - irqFirst]) { // IN0 / IN1 in short-pulse mode
      listenIrqInput(i);
      continue;
    }

    char label[6];
    inputLabel(i, label);
    String serString = "[";
    serString += label;

    inputVal[i] = readInput(i);

    // debounce inputs
    if (inputVal[i] == HIGH ) {
      if (doDebounce[i] == false && isSent[i] == false) {
        doDebounce[i] = true;
        debounceMS[i] = millis();
      }
      if ( isSent[i] == false &&  millis() - debounceMS[i] >= debounceTime[i] && doDebounce[i] == true) {
        debounceMS[i] = millis();
        doDebounce[i] = false;
        isSent[i] = true;
        serString += ",1]";
        Serial.println(serString); // REPORT via serial
        ethReportInput(i, 1);      // REPORT via Ethernet (see ethfunc.h)
        btnCounter += 1;
      }
    } else if (inputVal[i] == LOW && isSent[i] == true) {
      if (doDebounce[i] == false) {
        debounceMS[i] = millis();
        doDebounce[i] = true;
      }
      if (millis() - debounceMS[i] >= debounceTime[i]) {
        isSent[i] = false;
        debounceMS[i] = millis();
        doDebounce[i] = false;
        serString += ",0]";
        Serial.println(serString); // REPORT via serial
        ethReportInput(i, 0);      // REPORT via Ethernet (see ethfunc.h)
      }
    }  else {
      debounceMS[i] = millis();
      doDebounce[i] = false;
    }
  }
}
