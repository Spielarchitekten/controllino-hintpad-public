/*
   Ethernet functions for Controllino MAXI / MEGA (MINI has no Ethernet port)

   - Inputs  -> Hintpad: every input change is sent as a room event
                POST http://<hintpad>:4010/api/external-logs
                {"data":{"content":"<text>","origin":"<name>"}}
                <name> is always "CTRL-<MODEL>" or "CTRL-<MODEL>-<user part>",
                e.g. "CTRL-MEGA" or "CTRL-MEGA-Lobby"
                default text = serial text, e.g. [A3,1]; can be overridden per input.
                <RESET CONTROLLINO> and startup send all input states.
                Hintpad address: set on the settings page, or (plug and play)
                the device that last sent a POST command to the Controllino.
   - Hintpad -> Outputs: Hintpad "outgoing room events" (HTTP POST with any body)
                to http://<controllino>/. Always understood, without any setup:
                  [R0,1] / [D3,0]   switch output R0 on / D3 off
                  <22,1>            serial protocol (Arduino pin numbers)
                  <RESET CONTROLLINO>
                Additional custom trigger texts (on/off/toggle/pulse) on the settings page.
   - Settings page on http://<controllino>/ (GET), stored in EEPROM

   HTTP routes:
     GET  /        settings page
     GET  /help    help page
     *    /ctrlname  device name as plain text, e.g. CTRL-MEGA-Lobby
     GET  /cfg     configuration as JSON
     POST /cfg     save configuration (form-urlencoded)
     GET  /state   current input/output states as JSON
     POST /test    send a test room event to Hintpad
     *    (other)  incoming room event -> rules
*/

#include <Arduino.h>

// implemented in listenerfunc.h
void handleCommand(char* buf, bool fromSerial);
void inputLabel(int i, char* out);
void clearIrqLatch(int k);

#if CMODL != 1
#define ETH_ENABLED

#include <SPI.h>
#include <Ethernet.h>
#include <EEPROM.h>
#include "webpage.h"

#ifndef CONTROLLINO_ETHERNET_CHIP_SELECT
#define CONTROLLINO_ETHERNET_CHIP_SELECT 70
#endif

#define CFG_MAGIC    0xC7A2  // change to force a reset to defaults
#define CFG_STR      32      // max. text length incl. terminator
#define MAX_INPUTS   21
#define MAX_RULES    24
#define HTTP_TIMEOUT 1500    // ms
// every device name starts with "CTRL-<MODEL>"
#if CMODL == 3
#define NAME_PREFIX  "CTRL-MEGA"
#elif CMODL == 2
#define NAME_PREFIX  "CTRL-MAXI"
#else
#define NAME_PREFIX  "CTRL-MINI"
#endif
#define NAME_USER_MAX 21     // max. length of the user part ("CTRL-MEGA-" + 21 = 31)

struct NetCfg {
  uint16_t magic;
  uint8_t  mac[6];
  uint8_t  dhcp;
  uint8_t  ip[4], mask[4], gw[4], dns[4]; // keep these 4 together (compared with memcmp)
  uint8_t  hp[4];                         // Hintpad IP, 0.0.0.0 = reporting off
  uint16_t hpPort;
  char     origin[CFG_STR]; // user part of the device name, without "CTRL-<MODEL>-"
};

struct InEvt {   // room event texts per input
  char hi[CFG_STR];
  char lo[CFG_STR];
};

struct Rule {    // incoming room event -> output action
  char     trig[CFG_STR];
  uint8_t  type;   // 0 = none, 1 = digital, 2 = relay
  uint8_t  idx;    // D<idx> / R<idx>
  uint8_t  action; // 0 = off, 1 = on, 2 = toggle, 3 = pulse
  uint16_t ms;     // pulse length
};

#define ADDR_NET  0
#define ADDR_IN   128
#define ADDR_RULE (ADDR_IN + MAX_INPUTS * sizeof(InEvt))

// debounce times have their own magic, so adding them kept existing settings
#define DEB_MAGIC 0xDB01
#define DEB_MAX   5000 // ms
struct DebCfg {
  uint16_t magic;
  uint16_t ms[MAX_INPUTS];
};
#define ADDR_DEB (ADDR_RULE + MAX_RULES * sizeof(Rule))

// settings added later, own magic so existing settings are kept
#define EXT_MAGIC 0xE701
struct ExtCfg {
  uint16_t magic;
  uint8_t  irq[2];    // short-pulse (interrupt) mode for IN0 / IN1
  uint8_t  hpAuto[4]; // Hintpad IP detected from incoming commands
};
#define ADDR_EXT (ADDR_DEB + sizeof(DebCfg))

static_assert(sizeof(NetCfg) <= ADDR_IN, "NetCfg too large");
static_assert(ADDR_EXT + sizeof(ExtCfg) <= 4096, "EEPROM config too large");
static_assert(iocount3 <= MAX_INPUTS, "too many inputs");

NetCfg net;
ExtCfg ext;
EthernetServer server(80);
bool reportAllPending = false;  // send all input states (startup, <RESET CONTROLLINO>)
unsigned long hpFailAt = 0;     // last failed connection to Hintpad
bool hpFailed = false;
bool ethUp = false;
bool ethReinit = false;

// pulse timers, one per output: digital outputs first, then relays
bool          pulseOn   [iocount1 + iocount2];
unsigned long pulseStart[iocount1 + iocount2];
uint16_t      pulseMs   [iocount1 + iocount2];

// ---------- helpers ----------

// collects small writes into one packet (the W5100 sends one packet per write)
class BufPrint : public Print {
    EthernetClient &c;
    uint8_t b[128];
    uint8_t n = 0;
  public:
    BufPrint(EthernetClient &cl) : c(cl) {}
    size_t write(uint8_t ch) {
      b[n++] = ch;
      if (n == sizeof(b)) flush();
      return 1;
    }
    void flush() {
      if (n) c.write(b, n);
      n = 0;
    }
};

bool ipSet(const uint8_t *a) {
  return (a[0] | a[1] | a[2] | a[3]) && a[0] != 255;
}

// Hintpad address: manual setting first, otherwise the detected one (or NULL)
const uint8_t *hpTarget() {
  if (ipSet(net.hp)) return net.hp;
  if (ipSet(ext.hpAuto)) return ext.hpAuto;
  return NULL;
}

void printIP(Print &o, const uint8_t *a) {
  for (int i = 0; i < 4; i++) {
    if (i) o.print('.');
    o.print(a[i]);
  }
}

// prints a JSON string incl. quotes
void printJson(Print &o, const char *s) {
  o.print('"');
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o.print('\\');
    if ((uint8_t)*s >= 32) o.print(*s);
  }
  o.print('"');
}

int jsonLen(const char *s) {
  int n = 2;
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') n++;
    if ((uint8_t)*s >= 32) n++;
  }
  return n;
}

void printOutName(Print &o, uint8_t type, uint8_t idx) {
  o.print(type == 1 ? 'D' : 'R');
  o.print(idx);
}

bool parseIP(const char *s, uint8_t *out) {
  IPAddress a;
  if (!a.fromString(s)) return false;
  for (int i = 0; i < 4; i++) out[i] = a[i];
  return true;
}

// "D3" / "R5" -> type/idx, anything else -> type 0
void parseOut(const char *s, uint8_t &type, uint8_t &idx) {
  int i = atoi(s + 1);
  type = 0;
  idx = 0;
  if (s[0] == 'D' && i >= 0 && i < iocount1) type = 1;
  if (s[0] == 'R' && i >= 0 && i < iocount2) type = 2;
  if (type) idx = i;
}

int outState(uint8_t type, uint8_t idx) {
  if (type == 2) return digitalRead(outputR[idx]);
  if (idx < 20) return digitalRead(outputD[idx]);
  // MEGA D20-D23 (direct port access, see swfunc.h)
  if (idx == 20) return (PORTD >> 4) & 1;
  if (idx == 21) return (PORTD >> 5) & 1;
  if (idx == 22) return (PORTD >> 6) & 1;
  return (PORTJ >> 4) & 1;
}

void setOut(uint8_t type, uint8_t idx, int value) {
  turnDR(type == 1 ? outputD[idx] : outputR[idx], value, type, idx); // see swfunc.h
}

// ---------- configuration ----------

void ethDefaults() {
  memset(&net, 0, sizeof(net));
  net.magic = CFG_MAGIC;
  randomSeed(analogRead(CONTROLLINO_A0) ^ micros());
  net.mac[0] = 0x02; // locally administered, unique per device
  net.mac[1] = 0xC0;
  net.mac[2] = 0x11;
  for (int i = 3; i < 6; i++) net.mac[i] = random(256);
  net.dhcp = 1;
  uint8_t ip[4] = {192, 168, 0, 177}, mask[4] = {255, 255, 255, 0}, gw[4] = {192, 168, 0, 1};
  memcpy(net.ip, ip, 4);
  memcpy(net.mask, mask, 4);
  memcpy(net.gw, gw, 4);
  memcpy(net.dns, gw, 4);
  net.hpPort = 4010;
  net.origin[0] = 0; // device name "CTRL-<MODEL>"

  // Clearing the tables takes several seconds (EEPROM writes are slow).
  // The magic number is written LAST, so a reset in between (e.g. opening the
  // Serial Monitor right after upload) simply restarts the initialisation.
  Serial.println(F("ETH: initialising settings in EEPROM..."));
  EEPROM.put(ADDR_NET, (uint16_t)0);
  InEvt e;
  memset(&e, 0, sizeof(e));
  for (int i = 0; i < MAX_INPUTS; i++) EEPROM.put(ADDR_IN + i * sizeof(InEvt), e);
  Rule r;
  memset(&r, 0, sizeof(r));
  for (int i = 0; i < MAX_RULES; i++) EEPROM.put(ADDR_RULE + i * sizeof(Rule), r);
  EEPROM.put(ADDR_DEB, (uint16_t)0); // debounce times back to default
  EEPROM.put(ADDR_EXT, (uint16_t)0); // short-pulse mode off, no detected Hintpad
  for (int i = 0; i < iocount3; i++) debounceTime[i] = debounceDefault;
  net.magic = 0;
  EEPROM.put(ADDR_NET, net);
  net.magic = CFG_MAGIC;
  EEPROM.put(ADDR_NET, net.magic);
}

// treats unprogrammed (0xFF) or otherwise corrupt EEPROM text as empty
void cleanStr(char *s) {
  s[CFG_STR - 1] = 0;
  for (char *p = s; *p; p++) {
    if ((uint8_t)*p < 32 || (uint8_t)*p == 0xFF) {
      s[0] = 0;
      return;
    }
  }
}

// overrides debounceTime[] with saved values (if any were saved yet)
void loadDebounce() {
  DebCfg d;
  EEPROM.get(ADDR_DEB, d);
  if (d.magic != DEB_MAGIC) return;
  for (int i = 0; i < iocount3; i++) {
    if (d.ms[i] <= DEB_MAX) debounceTime[i] = d.ms[i];
  }
}

void saveDebounce() {
  DebCfg d;
  memset(&d, 0, sizeof(d));
  d.magic = DEB_MAGIC;
  for (int i = 0; i < iocount3; i++) d.ms[i] = debounceTime[i];
  EEPROM.put(ADDR_DEB, d); // only changed bytes are written
}

void loadExt() {
  EEPROM.get(ADDR_EXT, ext);
  if (ext.magic != EXT_MAGIC) {
    memset(&ext, 0, sizeof(ext));
    ext.magic = EXT_MAGIC;
  }
  for (int k = 0; k < 2; k++) {
    ext.irq[k] = (ext.irq[k] == 1);
    irqMode[k] = ext.irq[k];
  }
}

void saveExt() {
  for (int k = 0; k < 2; k++) ext.irq[k] = irqMode[k] ? 1 : 0;
  EEPROM.put(ADDR_EXT, ext); // only changed bytes are written
}

const char *skipSep(const char *v) {
  while (*v == '-' || *v == ' ' || *v == '_') v++;
  return v;
}

// stores the user part of the device name;
// a typed prefix like "CTRL-", "CTRL-MEGA-" or "CTRL-MAXI-" is removed
void setNameUser(const char *v) {
  while (*v == ' ') v++;
  if (!strncasecmp(v, "CTRL", 4)) {
    v = skipSep(v + 4);
    if (!strncasecmp(v, "MEGA", 4) || !strncasecmp(v, "MAXI", 4) || !strncasecmp(v, "MINI", 4)) {
      v = skipSep(v + 4);
    }
  }
  strlcpy(net.origin, v, NAME_USER_MAX + 1);
  int n = strlen(net.origin);
  while (n && net.origin[n - 1] == ' ') net.origin[--n] = 0;
}

// full device name: "CTRL-<MODEL>" or "CTRL-<MODEL>-<user part>"
void deviceName(char *out) { // out: CFG_STR bytes
  strcpy(out, NAME_PREFIX);
  if (net.origin[0]) {
    strcat(out, "-");
    strlcat(out, net.origin, CFG_STR);
  }
}

void loadIn(int i, InEvt &e) {
  EEPROM.get(ADDR_IN + i * sizeof(InEvt), e);
  cleanStr(e.hi);
  cleanStr(e.lo);
}

// invalid rules are disabled, so garbage can never address a non-existing output
void loadRule(int i, Rule &r) {
  EEPROM.get(ADDR_RULE + i * sizeof(Rule), r);
  cleanStr(r.trig);
  if (!((r.type == 1 && r.idx < iocount1) || (r.type == 2 && r.idx < iocount2))) {
    r.type = 0;
    r.idx = 0;
  }
  if (r.action > 3) r.action = 1;
  if (r.ms > 60000) r.ms = 1000;
}

void ethPrintInfo() {
  char name[CFG_STR];
  deviceName(name);
  Serial.print(F("ETH name: "));
  Serial.println(name);
  Serial.print(F("ETH IP: "));
  Serial.print(Ethernet.localIP());
  Serial.print(net.dhcp ? F(" (DHCP)") : F(" (static)"));
  Serial.print(F(" - Hintpad: "));
  const uint8_t *hp = hpTarget();
  if (hp) {
    printIP(Serial, hp);
    Serial.print(':');
    Serial.print(net.hpPort);
    Serial.println(hp == net.hp ? F(" (manual)") : F(" (detected)"));
  } else {
    Serial.println(F("auto (waiting for first command)"));
  }
}

// serial command <NETRESET>: back to DHCP, keeps MAC, Hintpad and event settings
void ethResetNetwork() {
  uint8_t ip[4] = {192, 168, 0, 177}, mask[4] = {255, 255, 255, 0}, gw[4] = {192, 168, 0, 1};
  net.dhcp = 1;
  memcpy(net.ip, ip, 4);
  memcpy(net.mask, mask, 4);
  memcpy(net.gw, gw, 4);
  memcpy(net.dns, gw, 4);
  EEPROM.put(ADDR_NET, net);
  Serial.println(F("ETH: network reset to DHCP"));
  ethReinit = true;
}

void ethStart() {
  Ethernet.init(CONTROLLINO_ETHERNET_CHIP_SELECT);
  bool ok = false;
  if (net.dhcp) {
    Serial.println(F("ETH: waiting for DHCP..."));
    ok = Ethernet.begin(net.mac, 6000, 2000);
    if (!ok) Serial.println(F("ETH: DHCP failed, using static IP"));
  }
  if (!ok) {
    Ethernet.begin(net.mac, IPAddress(net.ip), IPAddress(net.dns), IPAddress(net.gw), IPAddress(net.mask));
  }
  if (Ethernet.hardwareStatus() == EthernetNoHardware) {
    Serial.println(F("ETH IP: none (no Ethernet hardware found)"));
    ethUp = false;
    return;
  }
  Ethernet.setRetransmissionCount(3); // fail fast if Hintpad is offline
  server.begin();
  ethUp = true;
  ethPrintInfo();
  Serial.print(F("ETH settings: http://"));
  Serial.print(Ethernet.localIP());
  Serial.println('/');
}

void ethSetup() {
  EEPROM.get(ADDR_NET, net);
  if (net.magic != CFG_MAGIC) ethDefaults();
  loadDebounce();
  loadExt();
  cleanStr(net.origin);
  if (!strcmp(net.origin, "Controllino")) net.origin[0] = 0; // old default -> "CTRL-<MODEL>"
  setNameUser(net.origin); // normalise names saved by older versions
  if (net.dhcp > 1) net.dhcp = 1;
  for (int i = 0; i < iocount1 + iocount2; i++) pulseOn[i] = false;
  ethStart();
}

// ---------- Controllino -> Hintpad ----------

bool sendToHintpad(const char *content) {
  const uint8_t *hp = hpTarget();
  if (!ethUp || !hp) return false;
  // Hintpad offline: don't block the sketch with a connect timeout on every event
  if (hpFailed && millis() - hpFailAt < 3000) return false;
  EthernetClient h;
  h.setConnectionTimeout(500);
  if (!h.connect(IPAddress(hp), net.hpPort)) {
    Serial.println(F("ETH: Hintpad not reachable"));
    hpFailed = true;
    hpFailAt = millis();
    return false;
  }
  hpFailed = false;
  // {"data":{"content":"...","origin":"..."}}
  char name[CFG_STR];
  deviceName(name);
  int len = 31 + jsonLen(content) + jsonLen(name);
  BufPrint o(h);
  o.print(F("POST /api/external-logs HTTP/1.1\r\nHost: "));
  printIP(o, hp);
  o.print(':');
  o.print(net.hpPort);
  o.print(F("\r\nContent-Type: application/json\r\nContent-Length: "));
  o.print(len);
  o.print(F("\r\nConnection: close\r\n\r\n{\"data\":{\"content\":"));
  printJson(o, content);
  o.print(F(",\"origin\":"));
  printJson(o, name);
  o.print(F("}}"));
  o.flush();
  // give Hintpad a moment to answer, but never block for long
  unsigned long t = millis();
  while (!h.available() && h.connected() && millis() - t < 500);
  h.stop();
  return true;
}

// called on every reported input change (same moment as the serial report)
void ethReportInput(int i, int value) {
  if (!ethUp || !hpTarget()) return;
  InEvt e;
  loadIn(i, e);
  char *s = value ? e.hi : e.lo;
  char def[12];
  if (!*s) { // default: same text as on the serial port, e.g. [A3,1]
    char lb[6];
    inputLabel(i, lb);
    snprintf(def, sizeof(def), "[%s,%d]", lb, value ? 1 : 0);
    s = def;
  }
  sendToHintpad(s);
}

// called from reportInputs(); sent from ethLoop() once the current request is done
void ethReportAll() {
  reportAllPending = true;
}

void sendAllInputs() {
  reportAllPending = false;
  for (int i = 0; i < iocount3; i++) {
    ethReportInput(i, inputVal[i] == HIGH ? 1 : 0);
    if (hpFailed) break; // Hintpad offline, skip the rest
  }
}

// remembers the sender of a command as Hintpad (plug and play)
void learnHintpad(EthernetClient &c) {
  IPAddress rip = c.remoteIP();
  uint8_t a[4] = {rip[0], rip[1], rip[2], rip[3]};
  if (!ipSet(a) || !memcmp(a, ext.hpAuto, 4)) return;
  memcpy(ext.hpAuto, a, 4);
  hpFailed = false;
  saveExt();
  Serial.print(F("ETH: Hintpad detected at "));
  printIP(Serial, a);
  Serial.println();
}

// ---------- Hintpad -> Controllino ----------

void runRule(const Rule &r) {
  int slot = (r.type == 1) ? r.idx : iocount1 + r.idx;
  pulseOn[slot] = false;
  switch (r.action) {
    case 0: setOut(r.type, r.idx, 0); break;
    case 1: setOut(r.type, r.idx, 1); break;
    case 2: setOut(r.type, r.idx, !outState(r.type, r.idx)); break;
    case 3:
      setOut(r.type, r.idx, 1);
      pulseOn[slot] = true;
      pulseStart[slot] = millis();
      pulseMs[slot] = r.ms ? r.ms : 1000;
      break;
  }
}

void handlePulses() {
  for (int s = 0; s < iocount1 + iocount2; s++) {
    if (pulseOn[s] && millis() - pulseStart[s] >= pulseMs[s]) {
      pulseOn[s] = false;
      if (s < iocount1) setOut(1, s, 0);
      else setOut(2, s - iocount1, 0);
    }
  }
}

// executes serial-style commands like <22,1> or <RESET CONTROLLINO> found in s
int runInlineCommands(const char *s) {
  int n = 0;
  while ((s = strchr(s, '<'))) {
    const char *e = strchr(s + 1, '>');
    if (!e) break;
    size_t l = e - s - 1;
    if (l > 0 && l < 32) {
      char buf[32];
      memcpy(buf, s + 1, l);
      buf[l] = 0;
      if ((isdigit(buf[0]) && strchr(buf, ',')) || !strncmp(buf, "RESET CONTROLLINO", 17)) {
        handleCommand(buf, false);
        n++;
      }
    }
    s = e + 1;
  }
  return n;
}

// default output messages like [R0,1] or [D3,0] (same text the serial port reports)
int runDefaultOutputMessages(const char *s) {
  int n = 0;
  while ((s = strchr(s, '['))) {
    s++;
    uint8_t type = (*s == 'D') ? 1 : (*s == 'R') ? 2 : 0;
    if (!type || !isdigit(s[1])) continue;
    char *e;
    long idx = strtol(s + 1, &e, 10);
    if (e[0] != ',' || (e[1] != '0' && e[1] != '1') || e[2] != ']') continue;
    if (idx >= (type == 1 ? iocount1 : iocount2)) continue;
    pulseOn[type == 1 ? idx : iocount1 + idx] = false;
    setOut(type, idx, e[1] - '0');
    n++;
  }
  return n;
}

int processRoomEvent(const char *path, const char *body) {
  int n = runInlineCommands(body) + runDefaultOutputMessages(body);
  Rule r;
  for (int i = 0; i < MAX_RULES; i++) {
    loadRule(i, r);
    if (!r.trig[0] || !r.type) continue;
    if (strstr(path, r.trig) || strstr(body, r.trig)) {
      runRule(r);
      n++;
    }
  }
  return n;
}

// ---------- HTTP server ----------

// reads one line (without CR/LF), returns its length; long lines are truncated
int readLine(EthernetClient &c, char *buf, int max) {
  int n = 0;
  unsigned long t = millis();
  while (millis() - t < HTTP_TIMEOUT) {
    if (c.available()) {
      char ch = c.read();
      if (ch == '\n') break;
      if (ch != '\r' && n < max - 1) buf[n++] = ch;
    } else if (!c.connected()) {
      break;
    }
  }
  buf[n] = 0;
  return n;
}

// reads len bytes, keeps the first max-1 of them
void readBody(EthernetClient &c, long len, char *buf, int max) {
  int n = 0;
  unsigned long t = millis();
  while (len > 0 && millis() - t < HTTP_TIMEOUT) {
    if (c.available()) {
      char ch = c.read();
      len--;
      if (n < max - 1) buf[n++] = ch;
    } else if (!c.connected()) {
      break;
    }
  }
  buf[n] = 0;
}

void httpHead(Print &o, int code, const __FlashStringHelper *type) {
  o.print(F("HTTP/1.1 "));
  o.print(code);
  o.print(code == 200 ? F(" OK") : F(" Not Found"));
  o.print(F("\r\nContent-Type: "));
  o.print(type);
  o.print(F("\r\nConnection: close\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\n\r\n"));
}

void printIPField(Print &o, const __FlashStringHelper *name, const uint8_t *ip) {
  o.print(F(",\""));
  o.print(name);
  o.print(F("\":\""));
  printIP(o, ip);
  o.print('"');
}

void sendConfig(Print &o) {
  o.print(F("{\"model\":"));
  o.print(CMODL);
  o.print(F(",\"ver\":"));
  printJson(o, currentVersion.c_str());
  o.print(F(",\"mac\":\""));
  for (int i = 0; i < 6; i++) {
    if (i) o.print(':');
    if (net.mac[i] < 16) o.print('0');
    o.print(net.mac[i], HEX);
  }
  o.print(F("\",\"dhcp\":"));
  o.print(net.dhcp);
  printIPField(o, F("ip"), net.ip);
  printIPField(o, F("mask"), net.mask);
  printIPField(o, F("gw"), net.gw);
  printIPField(o, F("dns"), net.dns);
  o.print(F(",\"cur\":\""));
  o.print(Ethernet.localIP());
  o.print(F("\",\"hp\":\""));
  if (ipSet(net.hp)) printIP(o, net.hp);
  o.print(F("\",\"hpa\":\""));
  if (ipSet(ext.hpAuto)) printIP(o, ext.hpAuto);
  o.print(F("\",\"port\":"));
  o.print(net.hpPort);
  o.print(F(",\"org\":"));
  printJson(o, net.origin);
  char name[CFG_STR];
  deviceName(name);
  o.print(F(",\"name\":"));
  printJson(o, name);

  o.print(F(",\"ins\":["));
  for (int i = 0; i < iocount3; i++) {
    InEvt e;
    loadIn(i, e);
    char lb[6];
    inputLabel(i, lb);
    if (i) o.print(',');
    o.print('[');
    printJson(o, lb);
    o.print(',');
    printJson(o, e.hi);
    o.print(',');
    printJson(o, e.lo);
    o.print(',');
    o.print(debounceTime[i]);
    o.print(',');
    o.print(i >= iocount3 - 2 ? (irqMode[i - (iocount3 - 2)] ? 1 : 0) : -1); // short-pulse mode, -1 = n/a
    o.print(']');
  }

  o.print(F("],\"outs\":["));
  for (int i = 0; i < iocount1 + iocount2; i++) {
    if (i) o.print(',');
    o.print('"');
    if (i < iocount1) printOutName(o, 1, i);
    else printOutName(o, 2, i - iocount1);
    o.print('"');
  }

  o.print(F("],\"ev\":["));
  bool first = true;
  for (int i = 0; i < MAX_RULES; i++) {
    Rule r;
    loadRule(i, r);
    if (!r.trig[0]) continue;
    if (!first) o.print(',');
    first = false;
    o.print('[');
    printJson(o, r.trig);
    o.print(F(",\""));
    if (r.type) printOutName(o, r.type, r.idx);
    o.print(F("\","));
    o.print(r.action);
    o.print(',');
    o.print(r.ms);
    o.print(']');
  }
  o.print(F("]}"));
}

void sendState(Print &o) {
  o.print(F("{\"in\":["));
  for (int i = 0; i < iocount3; i++) {
    if (i) o.print(',');
    o.print(inputVal[i] == HIGH ? 1 : 0);
  }
  o.print(F("],\"out\":["));
  for (int i = 0; i < iocount1 + iocount2; i++) {
    if (i) o.print(',');
    o.print(i < iocount1 ? outState(1, i) : outState(2, i - iocount1));
  }
  o.print(F("]}"));
}

void applyField(const char *k, const char *v) {
  if      (!strcmp(k, "dhcp")) net.dhcp = atoi(v) ? 1 : 0;
  else if (!strcmp(k, "ip"))   parseIP(v, net.ip);
  else if (!strcmp(k, "mask")) parseIP(v, net.mask);
  else if (!strcmp(k, "gw"))   parseIP(v, net.gw);
  else if (!strcmp(k, "dns"))  parseIP(v, net.dns);
  else if (!strcmp(k, "hp")) {
    if (!*v) memset(net.hp, 0, 4);
    else parseIP(v, net.hp);
  }
  else if (!strcmp(k, "port")) {
    long p = atol(v);
    if (p > 0 && p < 65536) net.hpPort = p;
  }
  else if (!strcmp(k, "org")) setNameUser(v);
  else if (k[0] == 'i' && (k[1] == 'h' || k[1] == 'l')) {
    int n = atoi(k + 2);
    if (n < 0 || n >= iocount3) return;
    InEvt e;
    int addr = ADDR_IN + n * sizeof(InEvt);
    loadIn(n, e);
    strlcpy(k[1] == 'h' ? e.hi : e.lo, v, CFG_STR);
    EEPROM.put(addr, e); // only changed bytes are written
  }
  else if (k[0] == 'i' && k[1] == 'd') {
    int n = atoi(k + 2);
    if (n < 0 || n >= iocount3 || !*v) return;
    debounceTime[n] = constrain(atol(v), 0L, (long)DEB_MAX);
  }
  else if (k[0] == 'i' && k[1] == 'q') { // short-pulse mode IN0 / IN1
    int q = atoi(k + 2) - (iocount3 - 2);
    if (q < 0 || q > 1) return;
    bool on = atoi(v) != 0;
    if (on && !irqMode[q]) clearIrqLatch(q);
    irqMode[q] = on;
  }
  else if (k[0] == 'e') {
    int n = atoi(k + 2);
    if (n < 0 || n >= MAX_RULES) return;
    Rule r;
    int addr = ADDR_RULE + n * sizeof(Rule);
    loadRule(n, r);
    switch (k[1]) {
      case 't': strlcpy(r.trig, v, CFG_STR); break;
      case 'o': parseOut(v, r.type, r.idx); break;
      case 'a': r.action = constrain(atoi(v), 0, 3); break;
      case 'm': r.ms = constrain(atol(v), 0L, 60000L); break;
    }
    EEPROM.put(addr, r);
  }
}

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return 0;
}

// streams an application/x-www-form-urlencoded body field by field
void parseConfigForm(EthernetClient &c, long len) {
  char key[8], val[CFG_STR];
  uint8_t kn = 0, vn = 0, pct = 0, pv = 0;
  bool inVal = false;
  unsigned long t = millis();
  while (millis() - t < HTTP_TIMEOUT) {
    int ch = -1;
    if (len > 0) {
      if (!c.available()) {
        if (!c.connected()) break;
        continue;
      }
      ch = c.read();
      len--;
    }
    if (ch == '&' || ch == -1) { // field complete
      key[kn] = 0;
      val[vn] = 0;
      if (kn) applyField(key, val);
      kn = vn = pct = 0;
      inVal = false;
      if (ch == -1) break;
      continue;
    }
    if (!inVal) {
      if (ch == '=') inVal = true;
      else if (kn < sizeof(key) - 1) key[kn++] = ch;
      continue;
    }
    if (pct == 1) { pv = hexVal(ch) << 4; pct = 2; continue; }
    if (pct == 2) { ch = pv | hexVal(ch); pct = 0; }
    else if (ch == '%') { pct = 1; continue; }
    else if (ch == '+') ch = ' ';
    if (vn < CFG_STR - 1) val[vn++] = ch;
  }
}

void ethHandleClient(EthernetClient &c) {
  char line[80], method[8], path[64];
  readLine(c, line, sizeof(line));
  char *sp = strchr(line, ' ');
  if (!sp) {
    c.stop();
    return;
  }
  *sp = 0;
  strlcpy(method, line, sizeof(method));
  char *p = sp + 1;
  char *sp2 = strchr(p, ' ');
  if (sp2) *sp2 = 0;
  strlcpy(path, p, sizeof(path));

  long len = 0;
  while (readLine(c, line, sizeof(line)) > 0) {
    if (!strncasecmp(line, "Content-Length:", 15)) len = atol(line + 15);
  }

  bool post = !strcmp(method, "POST");
  BufPrint o(c);

  if (!post && (!strcmp(path, "/") || !strcmp(path, "/index.html"))) {
    httpHead(o, 200, F("text/html; charset=utf-8"));
    o.print((const __FlashStringHelper *)SETTINGS_PAGE);
  }
  else if (!strcmp(path, "/ctrlname")) { // any method
    char name[CFG_STR];
    deviceName(name);
    httpHead(o, 200, F("text/plain; charset=utf-8"));
    o.print(name);
  }
  else if (!post && !strcmp(path, "/help")) {
    httpHead(o, 200, F("text/html; charset=utf-8"));
    o.print((const __FlashStringHelper *)HELP_PAGE);
  }
  else if (!strcmp(path, "/cfg")) {
    if (post) {
      NetCfg old = net;
      parseConfigForm(c, len);
      EEPROM.put(ADDR_NET, net);
      saveDebounce();
      saveExt();
      ethReinit = old.dhcp != net.dhcp || memcmp(old.ip, net.ip, 16);
      httpHead(o, 200, F("application/json"));
      o.print(ethReinit ? F("{\"ok\":true,\"reinit\":true}") : F("{\"ok\":true,\"reinit\":false}"));
      Serial.println(F("ETH: settings saved"));
    } else {
      httpHead(o, 200, F("application/json"));
      sendConfig(o);
    }
  }
  else if (!post && !strcmp(path, "/state")) {
    httpHead(o, 200, F("application/json"));
    sendState(o);
  }
  else if (post && !strcmp(path, "/test")) {
    bool ok = sendToHintpad("Controllino test event");
    httpHead(o, 200, F("application/json"));
    o.print(ok ? F("{\"ok\":true}") : F("{\"ok\":false}"));
  }
  else if (!strcmp(path, "/favicon.ico")) {
    httpHead(o, 404, F("text/plain"));
  }
  else { // incoming room event from Hintpad
    static char body[200];
    readBody(c, len, body, sizeof(body));
    if (post) learnHintpad(c);
    int n = processRoomEvent(path, body);
    httpHead(o, 200, F("application/json"));
    o.print(F("{\"ok\":true,\"matched\":"));
    o.print(n);
    o.print('}');
  }
  o.flush();
  delay(1);
  c.stop();
}

void ethLoop() {
  handlePulses();
  if (ethReinit) { // network settings changed
    ethReinit = false;
    ethStart();
  }
  if (!ethUp) return;
  if (net.dhcp) Ethernet.maintain();
  EthernetClient c = server.available();
  if (c) ethHandleClient(c);
  if (reportAllPending) sendAllInputs();
}

#else
// MINI: no Ethernet
inline void ethSetup() {}
inline void ethLoop() {}
inline void ethReportInput(int, int) {}
inline void ethReportAll() {}
#endif
