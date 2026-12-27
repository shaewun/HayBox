#ifndef _CORE_MODE_SELECTION_HPP
#define _CORE_MODE_SELECTION_HPP

#include "core/CommunicationBackend.hpp"
#include "core/ControllerMode.hpp"
#include "core/KeyboardMode.hpp"

#include <config.pb.h>

extern KeyboardMode *current_kb_mode;

void set_mode(CommunicationBackend *backend, ControllerMode *mode);
void set_mode(CommunicationBackend *backend, KeyboardMode *mode);
void set_mode(CommunicationBackend *backend, GameModeConfig &mode_config, Config &config);
void set_mode(CommunicationBackend *backend, GameModeId mode_id, Config &config);
void select_mode(CommunicationBackend **backends, size_t backends_count, Config &config);
void setup_mode_activation_bindings(const GameModeConfig *mode_configs, size_t mode_configs_count);

/*
 * Changing profile or config while running. Not available on AVR.
 *
 * Profile numbers start at 1, like every index stored in Config. 0 means no profile.
 *
 * Call these only from the core that sends reports. Nothing else reads the config: the other core
 * only writes button states into InputState.
 */

/**
 * @brief The profile that the backend is running, or 0 if it is not running one from this config.
 */
size_t active_profile(CommunicationBackend *backend, const Config &config);

/**
 * @brief Whether set_mode() would accept this profile on this backend.
 */
bool can_run_profile(
    CommunicationBackend *backend,
    const GameModeConfig &mode_config,
    const Config &config
);

/**
 * @brief Switch all backends to a profile.
 *
 * @return false, with nothing changed, if there is no such profile or the primary backend cannot
 * run it
 */
bool activate_profile(
    CommunicationBackend **backends,
    size_t backends_count,
    Config &config,
    size_t profile
);

/**
 * @brief Replace the running config, and refresh everything that was worked out from the old one.
 *
 * Stays on the same profile number if the new config can run it. Otherwise uses the default profile
 * of the backend, or no profile at all.
 *
 * @param running_config The global config. Game modes hold pointers into it, so it is overwritten in
 * place
 * @param new_config An already validated config
 */
void apply_config(
    CommunicationBackend **backends,
    size_t backends_count,
    Config &running_config,
    const Config &new_config
);

#endif
