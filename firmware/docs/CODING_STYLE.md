# Coding Style Guide

This document defines the coding style for this project. It complements (but does not duplicate) the automated tools:

- **`.clang-format`** - Handles code formatting (indentation, braces, alignment, whitespace)
- **`.clang-tidy`** - Handles naming conventions via `readability-identifier-naming` (ClassCase, VariableCase, etc.)

## File Headers

Every file must contain a header stating the file responsibility:

- **Class headers**: Use Doxygen-style format with file description, purpose, and implementation details
- **`main.cpp`**: Describe the main application entry point and its responsibilities
- Keep descriptions concise (one sentence is often enough)

Example:

```cpp
/**
 * @file GpsParser.h
 * @brief Parses NMEA sentences from GPS hardware
 * @details Uses TinyGPS++ library for sentence parsing and validation
 */
```

## Modern C++ Conventions

This project uses modern C++ conventions. Prefer clean, widely compiler-supported constructs over outdated patterns:

- Use `#pragma once` for include guards
- Prefer `nullptr` over `NULL`
- Use `const` and `constexpr` where applicable
- Prefer `std::optional`, `std::variant`, `std::string_view` when appropriate
- Use range-based for loops
- Prefer `std::array` or `std::vector` over raw arrays when possible

## Code Organization

### No God-Files

Avoid large, monolithic files. If a file exceeds ~500 lines, consider refactoring:

- Split by responsibility
- Extract helper classes or functions
- Separate interface from implementation when it improves clarity

### File Structure

- **Library code**: `lib/<Name>/src/`
- **Application code**: `src/`
- **Global instances**: Created as `static` globals in [`src/main.cpp`](src/main.cpp), not in libraries
- **Include headers**: Use forward declarations to minimize coupling

## Design Patterns

This project uses established design patterns to keep the codebase maintainable, testable, and aligned with industry standards. When adding new functionality, prefer these patterns over ad-hoc solutions.

### Dependency Injection

Modules receive their dependencies from the outside (via `begin()` methods) rather than creating them internally. Constructor injection is avoided because Arduino/ESP32 constructors run before hardware initialization. See [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) for the full DI guidelines.

### Interface-Based Programming

Define abstract interfaces for components that may have multiple implementations or need to be mocked in tests.

- `IMqttPublisher` — narrow interface for MQTT publishing, implemented by `MqttPublisher` ([`lib/MqttPublisher/src/IMqttPublisher.h`](lib/MqttPublisher/src/IMqttPublisher.h))

Program against the interface, not the concrete class:

```cpp
// Good: depends on the interface
void handleStatus(IMqttPublisher& publisher);

// Avoid: depends on the concrete class
void handleStatus(MqttPublisher& publisher);
```

### When to Apply Patterns

- **Apply** when the code has clear seams (testable boundaries) or multiple implementations
- **Avoid over-engineering** — if a module has one implementation and no test requirement, a simple concrete class is fine
- **YAGNI** — don't add an interface "just in case"; add it when a second implementation or a test mock is needed

## Comments and Documentation

### No Historic References

Do not include comments or documentation describing how code was previously implemented or what it replaced. Only document the current implementation.

### Doxygen Documentation

- Use Doxygen-style comments for public methods and classes
- Document parameters and return values
- Provide usage examples where helpful
- Keep comments focused on "what" and "why", not "how"

Example:

```cpp
/**
 * @brief Initializes the GPS module
 * @param uartNum UART port number (0, 1, or 2)
 * @return true if initialization successful, false otherwise
 */
bool begin(int uartNum);
```

## Constants and Macros

- **Constants**: Use `SCREAMING_SNAKE_CASE` (not covered by clang-tidy naming rules)
- **Macros**: Use `SCREAMING_SNAKE_CASE`, avoid function-like macros when possible
- Prefer `constexpr` over `#define` for constants

```cpp
constexpr int MAX_RETRY_COUNT = 3;
constexpr uint32_t DEFAULT_BAUD_RATE = 115200;
```

## FreeRTOS Task Guidelines

### Task Management

- Use literal values directly in `xTaskCreate()` calls (avoid unnecessary constants)
- Default stack size: 4096 bytes, adjust based on complexity
- Always declare `TaskHandle_t mTaskHandle = nullptr` as a member
- Update handle on task creation, reset on task deletion

### Task Functions

- Use static task functions: `static void taskFunction(void* pvParameters)`
- Cast `this` parameter in static functions for class methods
- Use `pdMS_TO_TICKS()` for delays
- Use non-blocking queues and notifications with timeouts

Example:

```cpp
static void gpsTask(void* pvParameters) {
    GPSParser::GpsTaskParams* params = static_cast<GPSParser::GpsTaskParams*>(pvParameters);
    while (true) {
        // Task logic
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
```

### Task Lifecycle

- Implement proper `begin()` and `stopTask()` methods
- Use `vTaskDelete(NULL)` in task functions when done
- Handle task state with `m_taskRunning` flag or nullable task handle
- For embedded systems running indefinitely: Avoid destructors that delete tasks

## Memory Management

- Monitor RAM/Flash usage with `pio run`
- Keep tasks lean - avoid large buffers on stack
- Use `String` carefully, prefer `char[]` for performance-critical paths
- Be aware of stack vs heap allocation

## Common Pitfalls

### String in FreeRTOS Queues

Never pass structs with `String` members through `xQueueSend()`. FreeRTOS does a shallow byte copy, leaving dangling pointers. Use fixed-size `char[]` arrays instead.

### Pointer Arithmetic with NULL

Never subtract pointers when the source may be NULL (undefined behavior):

```cpp
// BAD
int index = strchr(path, '/') - path;  // Undefined if strchr returns NULL

// GOOD
char *pos = strchr(path, '/');
if (pos != NULL) {
    int index = pos - path;
    // ...
}
```

## Logging

- Use `ESP_LOGE()` for errors, `ESP_LOGW()` for warnings, `ESP_LOGI()` for info
- Include TAG constant for each module: `static const char *TAG = "ModuleName";`
- Log queue drops and resource limitations with counters
- Avoid spam: log periodically rather than every occurrence
- Use meaningful messages with context and units

Example:

```cpp
static const char *TAG = "AppConfig";
ESP_LOGI(TAG, "Config loaded — SSID: %s, MQTT broker: %s", ssid.c_str(), broker.c_str());
```

### Log verbosity

All project logging uses `ESP_LOGx`. Arduino-ESP32 3.x normally redefines those macros to Arduino `log_x()` calls, which are gated by `CORE_DEBUG_LEVEL`. To keep the native ESP-IDF logger, `-DUSE_ESP_IDF_LOG` is set in [`../platformio.ini`](../platformio.ini). Verbosity is then set in two places: `-DLOG_LOCAL_LEVEL=5` compiles the messages into the binary, and `esp_log_level_set("*", ESP_LOG_VERBOSE)` in [`../src/main.cpp`](../src/main.cpp) enables them at runtime. `sdkconfig.defaults` is not applied to Arduino builds because the framework ships precompiled SDK config headers. Arduino/library `log_x()` output stays at the framework default.

## Web UI Content

The WebServer serves static gzipped HTML/CSS/JS from PROGMEM via a pre-build [`tools/generate_webui_header.py`](tools/generate_webui_header.py) script. No runtime template processing is used — all web content is pre-compressed and embedded as `WEBUI_*` byte arrays in `WebContent.h`.

## Error Handling

- Log initialization failures
- Handle hardware errors gracefully (WiFi, GPS, display)
- Provide meaningful error messages
- Consider fallback behaviors where appropriate

## Build and Validation

- Run `pio run` to check program after **and during** changes to source files
- Always compile after code modifications
- Test task startup/shutdown sequences
- Verify queue communication

## Style Detection

When editing existing files, detect the coding style of that file and continue in that style. Consistency within a file is important.

## No Fancy Tricks

Maintainability and understandability is key. Avoid:

- Overly complex template metaprogramming
- Obscure language features
- Premature optimization
- Clever but unreadable code

Prefer simple, clear solutions that are easy to understand and maintain.
