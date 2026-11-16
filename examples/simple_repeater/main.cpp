#include <Arduino.h>   // needed for PlatformIO
#include <LittleFS.h>
#include <Mesh.h>

#include "MyMesh.h"

#ifdef DISPLAY_CLASS
  #include "UITask.h"
  static UITask ui_task(board, display);
#endif

#ifdef ETHERNET_ENABLED
  #define ETHERNET_CLI_BANNER "MeshCore Repeater CLI"
  #include <helpers/nrf52/EthernetCLI.h>
#endif

StdRNG fast_rng;
SimpleMeshTables tables;

MyMesh the_mesh(board, radio_driver, *new ArduinoMillis(), fast_rng, rtc_clock, tables);

void halt() {
  while (1) ;
}

static char command[160];
#ifdef ETHERNET_ENABLED
static char ethernet_command[160];
#endif

// For power saving
unsigned long POWERSAVING_FIRSTSLEEP_SECS = 120; // The first sleep (if enabled) from boot

#if defined(PIN_USER_BTN) && defined(_SEEED_SENSECAP_SOLAR_H_)
static unsigned long userBtnDownAt = 0;
#define USER_BTN_HOLD_OFF_MILLIS 1500
#endif

void setup() {
#ifdef QTPY_ESP32S2_WIO
  board.beginIndicator();
  Serial1.begin(115200, SERIAL_8N1, RX, TX);
  Serial1.println("QTPy debug UART ready");
  for (int i = 0; i < 10; i++) {  //  Testing serial outputs to see which work.
    Serial1.println("Serial1 UART test");
    delay(100);
  }
  //install_crash_gdbstub();
#endif

  Serial.begin(115200);
  delay(1000);
  for (int i = 0; i < 10; i++) {  //  Testing serial outputs to see which work.
    Serial.println("Serial test");
    delay(100);
  }
  board.begin();

#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI
  Serial1.println("Board initialized");
#endif

#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.begin();
#endif

#if defined(MESH_DEBUG) && defined(NRF52_PLATFORM)
  // give some extra time for serial to settle so
  // boot debug messages can be seen on terminal
  delay(5000);
#endif

#ifdef DISPLAY_CLASS
  if (display.begin()) {
    display.startFrame();
    display.setCursor(0, 0);
    display.print("Please wait...");
    display.endFrame();
  }
#endif

#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI
  Serial1.println("Starting radio initialization");
#endif
  if (!radio_init()) {
    MESH_DEBUG_PRINTLN("Radio init failed!");
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI
    Serial1.println("Radio initialization failed");
    board.setIndicatorColor(32, 0, 0);
#endif
    halt();
  }
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI
  Serial1.println("Radio initialization succeeded");
#endif

  fast_rng.begin(radio_driver.getRngSeed());

  FILESYSTEM* fs;
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  InternalFS.begin();
  fs = &InternalFS;
  IdentityStore store(InternalFS, "");

#elif defined(ESP32)

MESH_DEBUG_PRINTLN("Initializing LittleFS...");

  // Try mounting without formatting
  if (LittleFS.begin(false)) {
    MESH_DEBUG_PRINTLN("LittleFS is already initialized.");
    LittleFS.end();
  } else {
    MESH_DEBUG_PRINTLN("Mount failed. Formatting LittleFS...");
  // Format the filesystem partition
    if (!LittleFS.format()) {
      MESH_DEBUG_PRINTLN("LittleFS formatting failed.");
    }
    // Mount the newly formatted filesystem
    if (LittleFS.begin(false)) {
      MESH_DEBUG_PRINTLN("LittleFS initialized successfully!");
      LittleFS.end();
    } else {
      MESH_DEBUG_PRINTLN("LittleFS mount failed after formatting.");
    }
  }  
  bool fs_mounted = LittleFS.begin(false);
  MESH_DEBUG_PRINTLN("LittleFS mount result: %s", fs_mounted ? "success" : "failed");
  //if (!fs_mounted) {
  //  Serial.println("ERROR: LittleFS mount failed; refusing to format persistent storage");
  //  halt();
  //}
  MESH_DEBUG_PRINTLN("LittleFS bytes: total=%lu used=%lu",
                     (unsigned long)LittleFS.totalBytes(), (unsigned long)LittleFS.usedBytes());
  fs = &LittleFS;
  
  IdentityStore store(LittleFS, "/identity");
  store.begin();
#elif defined(RP2040_PLATFORM)
  LittleFS.begin();
  fs = &LittleFS;
  IdentityStore store(LittleFS, "/identity");
  store.begin();
#else
  #error "need to define filesystem"
#endif
  if (!store.load("_main", the_mesh.self_id)) {
    MESH_DEBUG_PRINTLN("Generating new keypair");
    the_mesh.self_id = radio_new_identity();   // create new random identity
    int count = 0;
    while (count < 10 && (the_mesh.self_id.pub_key[0] == 0x00 || the_mesh.self_id.pub_key[0] == 0xFF)) {  // reserved id hashes
      the_mesh.self_id = radio_new_identity(); count++;
    }
    store.save("_main", the_mesh.self_id);
  }

  Serial.print("Repeater ID: ");
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI
  Serial1.print("Repeater ID: ");
#endif

  mesh::Utils::printHex(Serial, the_mesh.self_id.pub_key, PUB_KEY_SIZE); Serial.println();
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI
  mesh::Utils::printHex(Serial1, the_mesh.self_id.pub_key, PUB_KEY_SIZE); Serial1.println();
#endif


  command[0] = 0;
#ifdef ETHERNET_ENABLED
  ethernet_command[0] = 0;
#endif

  sensors.begin();

  the_mesh.begin(fs);

#ifdef DISPLAY_CLASS
  ui_task.begin(the_mesh.getNodePrefs(), FIRMWARE_BUILD_DATE, FIRMWARE_VERSION);
#endif

#ifdef ETHERNET_ENABLED
  ethernet_start_task();
#endif

  // send out initial zero hop Advertisement to the mesh
#if ENABLE_ADVERT_ON_BOOT == 1
  the_mesh.sendSelfAdvertisement(16000, false);
#endif

  board.onBootComplete();
}

void loop() {
  // Handle Serial CLI
  int len = strlen(command);
  // `command` must stay NUL-terminated within its bounds. If it ever isn't,
  // strlen() above can return >= sizeof(command) and the loop below would then
  // index past the buffer, so clamp defensively.
  if (len >= (int)sizeof(command)) {
    command[0] = 0;
    len = 0;
  }
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI   
  while (Serial1.available() && len < sizeof(command)-1) {
    char c = Serial1.read();
    if (c != '\n') {
      command[len++] = c;
      command[len] = 0;
      Serial1.print(c);
    }
    if (c == '\r') break;
  }

#else
  while (Serial.available() && len < sizeof(command)-1) {
    char c = Serial.read();
    if (c != '\n') {
      command[len++] = c;
      command[len] = 0;
      Serial.print(c);
    }
    if (c == '\r') break;
  }
#endif
  if (len == sizeof(command)-1) {  // buffer full: treat as a completed line
    command[sizeof(command)-2] = '\r';  // place end-of-line marker inside the buffer
    command[sizeof(command)-1] = 0;     // keep the buffer NUL-terminated
  }

  if (len > 0 && command[len - 1] == '\r') {  // received complete line
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI 
    Serial1.print('\n');
#else
    Serial.print('\n');
#endif
    command[len - 1] = 0;  // replace newline with C string null terminator
    char reply[160];
    reply[0] = 0;
#ifdef ETHERNET_ENABLED
    if (!ethernet_handle_command(command, reply)) {
      the_mesh.handleCommand(0, command, reply);
    }
#else
    the_mesh.handleCommand(0, command, reply);  // NOTE: there is no sender_timestamp via serial!
#endif
    if (reply[0]) {
#ifdef QTPY_ESP32S2_WIO && QTPY_ESP32S2_UART_CLI  
      Serial1.print("  -> "); Serial1.println(reply);
#else
      Serial.print("  -> "); Serial.println(reply);
#endif
    }

    command[0] = 0;  // reset command buffer
  }

  board.loop();   // let the board feed its watchdog, run periodic housekeeping

#ifdef ETHERNET_ENABLED
  ethernet_loop_maintain();
  if (ethernet_read_line(ethernet_command, sizeof(ethernet_command))) {
    char reply[160];
    reply[0] = 0;
    if (!ethernet_handle_command(ethernet_command, reply)) {
      the_mesh.handleCommand(0, ethernet_command, reply);
    }
    ethernet_send_reply(reply);
    ethernet_command[0] = 0;
  }
#endif

#if defined(PIN_USER_BTN) && defined(_SEEED_SENSECAP_SOLAR_H_) && !defined(DISPLAY_CLASS)
  // Hold the user button to power off the SenseCAP Solar repeater.
  int btnState = digitalRead(PIN_USER_BTN);
  if (btnState == LOW) {
    if (userBtnDownAt == 0) {
      userBtnDownAt = millis();
    } else if ((unsigned long)(millis() - userBtnDownAt) >= USER_BTN_HOLD_OFF_MILLIS) {
      Serial.println("Powering off...");
      LittleFS.end();
      board.powerOff();  // does not return
    }
  } else {
    userBtnDownAt = 0;
  }
#endif

  the_mesh.loop();
  sensors.loop();
#ifdef DISPLAY_CLASS
  ui_task.loop();
#endif
  rtc_clock.tick();

#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.loop();
#endif
  if (the_mesh.getNodePrefs()->powersaving_enabled && !the_mesh.hasPendingWork()) {
#if defined(NRF52_PLATFORM)
    board.sleep(0); // nrf ignores seconds param, sleeps whenever possible
#else
    if (the_mesh.millisHasNowPassed(POWERSAVING_FIRSTSLEEP_SECS * 1000)) { // To check if it is time to sleep
      board.sleep(30); // Sleep. Wake up after a while or when receiving a LoRa packet
    }
#endif
  }
}
