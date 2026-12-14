/**
 * @file power_states.hpp
 * @brief What the power manager published on channels::power_state, as a test listener saw it.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "channels.hpp"

#include <vector>

/** @brief The power states published since the last call. */
[[nodiscard]] std::vector<channels::PowerStatus> published_power_states();
