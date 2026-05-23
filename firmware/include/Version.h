/**
 * @file Version.h
 * @brief Single source of truth for product name and version
 *
 * Product name and version are injected via PlatformIO build flags
 * (-DPRODUCT_NAME and -DPRODUCT_VERSION). No hardcoded strings elsewhere.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

namespace Version {
    constexpr const char *Name = PRODUCT_NAME;
    constexpr const char *Number = PRODUCT_VERSION;
    constexpr const char *BuildDate = __DATE__ " " __TIME__;
    constexpr const char *FullLabel = PRODUCT_NAME " v" PRODUCT_VERSION;
} // namespace Version
