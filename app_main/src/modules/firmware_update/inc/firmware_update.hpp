/**
 * @file firmware_update.hpp
 * @brief firmware_update::Tracker: an upload's progress, from MCUmgr's events
 *        (UI spec: Firmware update).
 *
 * Pure, no Zephyr. It reports only changes, so at most one state per percent.
 * Once the image is in, the device restarts into it, so it ignores the rest.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace firmware_update
{

enum class Status : std::uint8_t {
    running,    // percent: of the image received
    restarting, // the image is in, and the device restarts into it
    failed,
};

struct State {
    Status status;
    std::uint8_t percent;

    friend bool operator==( const State &, const State & ) = default;
};

class Tracker
{
public:
    [[nodiscard]] std::optional<State> on_started() noexcept;
    /** @param received Bytes of the image in, with this chunk. @param size The image's. */
    [[nodiscard]] std::optional<State> on_chunk( std::size_t received, std::size_t size ) noexcept;
    /** @brief The image is in, and marked to boot. */
    [[nodiscard]] std::optional<State> on_uploaded() noexcept;
    /** @brief A write failed, or the image couldn't be marked to boot. */
    [[nodiscard]] std::optional<State> on_stopped() noexcept;
    /** @brief The phone left: MCUmgr doesn't notice an upload stopping halfway. */
    [[nodiscard]] std::optional<State> on_disconnected() noexcept;

private:
    [[nodiscard]] std::optional<State> run( std::uint8_t percent ) noexcept;
    [[nodiscard]] std::optional<State> fail() noexcept;

    std::optional<State> state_; // none while no upload runs
};

} // namespace firmware_update
