#include <gamecoe/component/camera.hpp>
#include <gamecoe/component/camera_matrices.hpp>
#include <gamecoe/component/collision_callbacks.hpp>
#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/shape_collider.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/core/input.hpp>
#include <gamecoe/core/time.hpp>
#include <gamecoe/graphics/vertex_array.hpp>
#include <gamecoe/system/camera_system.hpp>
#include <gamecoe/system/transform_system.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe/utils/paths.hpp>
#include <gamecoe_config.hpp>
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#if GAMECOE_USE_OPENGL
    #include <glad/gl.h>
#endif

#include <GLFW/glfw3.h>

#if defined(__linux__) && GAMECOE_QUIET_GRAPHICS_WARNINGS
    #include <fcntl.h>
    #include <unistd.h>
    #include <cstdlib>
#endif

namespace gamecoe
{
    namespace
    {
        constexpr const char *TRANSFORM_SYSTEM_NAME = "transform_system";
        constexpr const char *COLLISION_SYSTEM_NAME = "collision_system";
        constexpr const char *CAMERA_SYSTEM_NAME = "camera_system";

        bool g_game_alive = false;
        std::string g_glfw_errors;

        void collect_glfw_error(int, const char *description)
        {
            if (!g_glfw_errors.empty()) g_glfw_errors += '\n';
            g_glfw_errors += description;
        }

        bool init_glfw()
        {
            g_glfw_errors.clear();

#if defined(__linux__) && GAMECOE_QUIET_GRAPHICS_WARNINGS
            setenv("EGL_LOG_LEVEL", "fatal", 0);
            setenv("LIBGL_DEBUG", "quiet", 0);

            // libdecor prints its warnings straight to stderr
            std::fflush(stderr);
            const int saved_stderr = dup(STDERR_FILENO);
            const int dev_null = open("/dev/null", O_WRONLY);
            if (saved_stderr >= 0 && dev_null >= 0) dup2(dev_null, STDERR_FILENO);
            if (dev_null >= 0) close(dev_null);
#endif

            const GLFWerrorfun previous = glfwSetErrorCallback(collect_glfw_error);
            const bool initialized = glfwInit();
            glfwSetErrorCallback(previous);

#if defined(__linux__) && GAMECOE_QUIET_GRAPHICS_WARNINGS
            std::fflush(stderr);
            if (saved_stderr >= 0)
            {
                dup2(saved_stderr, STDERR_FILENO);
                close(saved_stderr);
            }
#endif

            return initialized;
        }

        void shutdown_subsystems(bool logcoe_up, bool glfw_up, bool soundcoe_up)
        {
            if (soundcoe_up) soundcoe::shutdown();
            if (glfw_up) glfwTerminate();
            if (logcoe_up) logcoe::shutdown();
        }

        std::int8_t clamp_layer(int layer, const std::string &caller)
        {
            constexpr int min_layer = std::numeric_limits<std::int8_t>::min();
            constexpr int max_layer = std::numeric_limits<std::int8_t>::max();
            if (layer < min_layer || layer > max_layer)
            {
                logcoe::warning(caller + ": layer " + std::to_string(layer) + " out of range [" +
                                std::to_string(min_layer) + ", " + std::to_string(max_layer) + "], clamped");
                layer = std::clamp(layer, min_layer, max_layer);
            }
            return static_cast<std::int8_t>(layer);
        }

        bool is_collision_layer(int layer)
        {
            return layer >= 0 && layer < components::collision_layer::COUNT;
        }

        std::string join_names(const std::vector<std::string> &names, std::string_view separator)
        {
            std::string joined;
            for (std::size_t i = 0; i < names.size(); ++i)
            {
                if (i > 0) joined += separator;
                joined += std::format("\"{}\"", names[i]);
            }
            return joined;
        }

        std::string join_ids(const std::vector<std::uint32_t> &ids)
        {
            std::string joined;
            for (std::size_t i = 0; i < ids.size(); ++i)
            {
                if (i > 0) joined += ", ";
                joined += std::to_string(ids[i]);
            }
            return joined;
        }

        void log_schedule_diagnostics(const std::vector<systems::scheduler::diagnostic> &diagnostics)
        {
            using enum systems::scheduler::diagnostic_kind;

            for (const systems::scheduler::diagnostic &d : diagnostics)
            {
                switch (d.kind)
                {
                    case cycle_forced:
                    {
                        // TODO: log component names instead of ids.
                        std::string message = std::format(
                            "game::prepare_to_play(): systems {} depend on each other through their component access. "
                            "\"{}\" runs first. "
                            "Use game::run_before() to choose the order.",
                            join_names(d.systems, ", "), d.systems.front());
                        if (!d.components.empty())
                            message += std::format(" Conflicting component ids: {}", join_ids(d.components));
                        logcoe::warning(message);
                        break;
                    }
                    case hint_overrides_edge:
                        // TODO: log component names instead of ids.
                        logcoe::debug(std::format("game::prepare_to_play(): run_before(\"{}\", \"{}\") "
                                                  "changes the order derived from component access (component ids: {})",
                                                  d.systems[0], d.systems[1], join_ids(d.components)));
                        break;
                    case hint_unknown_system:
                        logcoe::warning(std::format("game::run_before(): unknown system {}, hint skipped",
                                                    join_names(d.systems, ", ")));
                        break;
                    case hint_self_reference:
                        logcoe::warning(std::format("game::run_before(): \"{}\" cannot run before itself, hint skipped",
                                                    d.systems.front()));
                        break;
                    case hint_contradiction:
                        logcoe::warning(std::format("game::run_before(\"{}\", \"{}\") contradicts earlier hints ({}), "
                                                    "hint skipped",
                                                    d.systems.back(), d.systems.front(),
                                                    join_names(d.systems, " -> ")));
                        break;
                }
            }
        }
    } // namespace

    game::game(gamecoe::window &&main_window, const color &background_color) : m_window(std::move(main_window))
    {
        set_background_color(background_color);

        components::transform camera_transform;
        camera_transform.position.z = 10.0f;
        m_default_camera = m_entities.create(camera_transform);
        m_entities.add_component<components::camera>(m_default_camera);
        m_active_camera = m_default_camera;
    }

    game::game(game &&other) noexcept
        : m_entities(std::move(other.m_entities)), m_window(std::move(other.m_window)),
          m_scenes(std::move(other.m_scenes)), m_active_scenes(std::move(other.m_active_scenes)),
          m_pending_scene_ops(std::move(other.m_pending_scene_ops)), m_systems(std::move(other.m_systems)),
          m_system_hints(std::move(other.m_system_hints)), m_destroy_queue(std::move(other.m_destroy_queue)),
          m_contact_pairs(std::move(other.m_contact_pairs)), m_default_camera(other.m_default_camera),
          m_active_camera(other.m_active_camera), m_separated_layers(other.m_separated_layers),
          m_background_color(other.m_background_color), m_playing(other.m_playing)
    {
        other.m_window.reset();
    }

    game::~game()
    {
        if (!m_window.has_value()) return; // already moved from, nothing to clean up

        m_entities.clear();
        graphics::vertex_array::destroy_shape_vertex_arrays();
        m_window.reset();
        shutdown_subsystems(true, true, true);
        g_game_alive = false;
    }

    std::expected<game, error> game::create(const std::string &title,
                                            std::uint32_t width,
                                            std::uint32_t height,
                                            const color &background_color,
                                            logcoe::LogLevel log_level
#if GAMECOE_AUDIO
                                            ,
                                            const soundcoe::init_config &soundcoe_config
#endif
    )
    {
        GAMECOE_ASSERT_GUARD(!g_game_alive, "game::create(): a game instance is already alive",
                             std::unexpected(error{ error_code::game_already_alive,
                                                    "game::create(): a game instance is already alive" }));

        struct garbage_collector
        {
            bool logcoe_up = false, glfw_up = false, soundcoe_up = false, game_claimed = false;

            garbage_collector() = default;
            garbage_collector(const garbage_collector &) = delete;
            garbage_collector &operator=(const garbage_collector &) = delete;

            ~garbage_collector()
            {
                shutdown_subsystems(logcoe_up, glfw_up, soundcoe_up);
                if (game_claimed) g_game_alive = false;
            }
        } gc;

        g_game_alive = true;
        gc.game_claimed = true;

        // Always init at DEBUG so window::create()'s own info log below isn't silently dropped;
        // narrows to the caller's requested log_level right after.
        logcoe::initialize(logcoe::LogLevel::DEBUG, title);
        gc.logcoe_up = true;

        const bool glfw_initialized = init_glfw();
        if (!g_glfw_errors.empty() && (!glfw_initialized || !GAMECOE_QUIET_GRAPHICS_WARNINGS))
            std::fprintf(stderr, "%s\n", g_glfw_errors.c_str());
        if (!glfw_initialized)
        {
            std::string message = "game::create(): Failed to initialize glfw";
            if (!g_glfw_errors.empty()) message += ": " + g_glfw_errors;
            return std::unexpected(internal::make_error(error_code::glfw_init_failure, message));
        }
        gc.glfw_up = true;

        auto main_window = gamecoe::window::create(title, width, height);
        if (!main_window) return std::unexpected(main_window.error());

#if GAMECOE_USE_OPENGL
        if (!gladLoadGL(glfwGetProcAddress))
            return std::unexpected(
                internal::make_error(error_code::glad_load_failure, "game::create(): Failed to load glad"));

        glEnable(GL_DEPTH_TEST);
        glEnable(GL_MULTISAMPLE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
#endif

#if GAMECOE_AUDIO
        auto audio_dir = resolve_path(soundcoe_config.audioRootDirectory);
        if (!audio_dir) return std::unexpected(audio_dir.error());

        soundcoe::init_config resolved_config = soundcoe_config;
        resolved_config.audioRootDirectory = std::move(*audio_dir);

        if (!soundcoe::initialize(resolved_config))
            return std::unexpected(internal::make_error(error_code::soundcoe_init_failure,
                                                        "game::create(): Failed to initialize soundcoe"));
        gc.soundcoe_up = true;
#endif

        gc.logcoe_up = gc.glfw_up = gc.soundcoe_up = gc.game_claimed = false;

        logcoe::setLogLevel(log_level);
        logcoe::info("game::create(): created \"" + title + "\"");

        return game{ std::move(*main_window), background_color };
    }

    gamecoe::entities &game::entities()
    {
        GAMECOE_ASSERT_LOG(m_window.has_value(), "game::entities(): called on a moved-from game");

        return m_entities;
    }

    const gamecoe::entities &game::entities() const
    {
        GAMECOE_ASSERT_LOG(m_window.has_value(), "game::entities(): called on a moved-from game");

        return m_entities;
    }

    const gamecoe::window *game::window() const
    {
        return m_window.has_value() ? &(*m_window) : nullptr;
    }

    entity game::default_camera() const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::default_camera(): called on a moved-from game",
                             entity::invalid());

        return m_default_camera;
    }

    entity game::active_camera() const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::active_camera(): called on a moved-from game",
                             entity::invalid());

        for (entity camera : { m_active_camera, m_default_camera })
        {
            if (m_entities.has_component<components::camera_matrices>(camera) && m_entities.is_active(camera))
                return camera;
        }
        return entity::invalid();
    }

    void game::set_active_camera(entity camera)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::set_active_camera(): called on a moved-from game");
        GAMECOE_ASSERT_GUARD(m_entities.valid(camera), "game::set_active_camera(): entity is not valid");
        GAMECOE_ASSERT_GUARD(m_entities.has_component<components::camera_matrices>(camera),
                             "game::set_active_camera(): entity has no camera_matrices");

        m_active_camera = camera;
        logcoe::debug(std::format("game::set_active_camera(): active camera is entity {}", camera.id()));
    }

    const color &game::background_color() const
    {
        GAMECOE_ASSERT_LOG(m_window.has_value(), "game::background_color(): called on a moved-from game");

        return m_background_color;
    }

    void game::set_background_color(const color &background_color)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::set_background_color(): called on a moved-from game");

        m_background_color = background_color;
#if GAMECOE_USE_OPENGL
        auto bg = m_background_color.normalized();
        glClearColor(bg.r, bg.g, bg.b, bg.a);
#endif
    }

    void game::set_log_level(logcoe::LogLevel level)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::set_log_level(): called on a moved-from game");

        logcoe::setLogLevel(level);
    }

    game::scene_metadata *game::find_scene(scene_id id)
    {
        auto it = m_scenes.find(id);
        return it != m_scenes.end() ? &it->second : nullptr;
    }

    const game::scene_metadata *game::find_scene(scene_id id) const
    {
        auto it = m_scenes.find(id);
        return it != m_scenes.end() ? &it->second : nullptr;
    }

    void game::insert_active_scene_sorted(scene_id id, std::int8_t layer)
    {
        auto pos = std::ranges::upper_bound(m_active_scenes, layer, {},
                                            [this](scene_id b) { return m_scenes.find(b)->second.layer; });
        m_active_scenes.insert(pos, id);
    }

    bool game::has_scene(scene_id id) const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::has_scene(): called on a moved-from game", false);

        return m_scenes.contains(id);
    }

    scene_status game::status(scene_id id) const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::status(): called on a moved-from game",
                             scene_status::unloaded);

        const scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::status(): scene is not registered", scene_status::unloaded);
        return meta->status;
    }

    std::int8_t game::scene_layer(scene_id id) const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::scene_layer(): called on a moved-from game", 0);

        const scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::scene_layer(): scene is not registered", 0);
        return meta->layer;
    }

    void game::set_scene_layer(scene_id id, int layer)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::set_scene_layer(): called on a moved-from game");

        scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::set_scene_layer(): scene is not registered");

        const std::int8_t new_layer = clamp_layer(layer, "game::set_scene_layer()");
        if (new_layer == meta->layer) return;

        const std::int8_t old_layer = meta->layer;

        if (meta->status == scene_status::active)
        {
            std::erase(m_active_scenes, id);
            insert_active_scene_sorted(id, new_layer);
        }

        meta->layer = new_layer;

        logcoe::debug("game::set_scene_layer(): scene \"" + to_string(id) + "\" layer changed from " +
                      std::to_string(old_layer) + " to " + std::to_string(new_layer));
    }

    void game::set_layers_collide(int a, int b, bool collide)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::set_layers_collide(): called on a moved-from game");
        GAMECOE_ASSERT_GUARD(is_collision_layer(a) && is_collision_layer(b),
                             "game::set_layers_collide(): layer is out of range [0, 31]");

        if (collide)
        {
            m_separated_layers[a] &= ~(1U << b);
            m_separated_layers[b] &= ~(1U << a);
        }
        else
        {
            m_separated_layers[a] |= 1U << b;
            m_separated_layers[b] |= 1U << a;
        }

        logcoe::debug(std::format("game::set_layers_collide(): layers {} and {} {}", a, b,
                                  collide ? "collide" : "don't collide"));
    }

    bool game::layers_collide(int a, int b) const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::layers_collide(): called on a moved-from game", false);
        GAMECOE_ASSERT_GUARD(is_collision_layer(a) && is_collision_layer(b),
                             "game::layers_collide(): layer is out of range [0, 31]", false);

        return (m_separated_layers[a] & (1U << b)) == 0;
    }

    std::vector<entity> game::scene_entities(scene_id id) const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::scene_entities(): called on a moved-from game",
                             std::vector<entity>{});
        GAMECOE_ASSERT_GUARD(has_scene(id), "game::scene_entities(): scene is not registered", std::vector<entity>{});

        return m_entities.scene_entities(id);
    }

    void game::queue_destroy(entity e)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::queue_destroy(): called on a moved-from game");

        if (!m_entities.valid(e))
        {
            logcoe::debug("game::queue_destroy(): entity already invalid, ignoring");
            return;
        }

        m_destroy_queue.push_back(e);
    }

    void game::create_scene(scene_id id, scene_builder builder, int layer)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::create_scene(): called on a moved-from game");
        GAMECOE_ASSERT_GUARD(!m_playing, "game::create_scene(): scene cannot be created during game::play()");
        GAMECOE_ASSERT_GUARD(!m_scenes.contains(id), "game::create_scene(): scene is already registered");
        GAMECOE_ASSERT_GUARD(builder != nullptr, "game::create_scene(): scene builder is null");

        m_scenes.emplace(id, scene_metadata(builder, clamp_layer(layer, "game::create_scene()")));
        logcoe::debug("game::create_scene(): registered scene \"" + to_string(id) + "\"");
    }

    void game::load_scene(scene_id id)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::load_scene(): called on a moved-from game");

        scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::load_scene(): scene is not registered");

        if (!m_playing)
        {
            // Not playing yet, queue this for prepare_to_play()'s startup drain instead of running now.
            m_pending_scene_ops.push_back({ id, scene_status::loaded });
            return;
        }

        GAMECOE_ASSERT_GUARD(meta->status == scene_status::unloaded, "game::load_scene(): scene is not unloaded");

        const std::string scene_name = to_string(id);

        if (!soundcoe::preloadScene(scene_name))
            logcoe::warning("game::load_scene(): no audio preloaded for scene \"" + scene_name + "\"");

        meta->pending.reserve_from_last_build();
        meta->builder(meta->pending);

        meta->status = scene_status::loaded;
        logcoe::info("game::load_scene(): loaded scene \"" + scene_name + "\" (" +
                     std::to_string(meta->pending.spawn_count()) + " pending entities)");
    }

    void game::activate_scene(scene_id id)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::activate_scene(): called on a moved-from game");

        scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::activate_scene(): scene is not registered");

        if (!m_playing)
        {
            // Not playing yet, queue this for prepare_to_play()'s startup drain instead of running now.
            m_pending_scene_ops.push_back({ id, scene_status::active });
            return;
        }

        GAMECOE_ASSERT_GUARD(meta->status == scene_status::loaded || meta->status == scene_status::inactive,
                             "game::activate_scene(): scene is not loaded or inactive");

        // meta->status is set to active before the pending command_buffer flushes,
        // so if a potential command will call activate_scene on this id - it will see the status as active
        const scene_status prev_status = meta->status;
        meta->status = scene_status::active;

        if (m_entities.set_scene_frozen(id, false))
            logcoe::debug("game::activate_scene(): cleared a stray freeze on scene \"" + to_string(id) + "\"");

        std::size_t activated_count = 0;
        if (prev_status == scene_status::loaded)
        {
            activated_count = meta->pending.spawn_count();
            meta->pending.flush(m_entities, id);
        }
        else
        {
            // Resuming only lifts the scene pause. Entities deactivated on their own stay inactive.
            activated_count = m_entities.set_scene_paused(id, false);
        }

        insert_active_scene_sorted(id, meta->layer);

        logcoe::info("game::activate_scene(): activated scene \"" + to_string(id) + "\" (" +
                     std::to_string(activated_count) + " entities)");
    }

    void game::deactivate_scene(scene_id id)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::deactivate_scene(): called on a moved-from game");

        scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::deactivate_scene(): scene is not registered");

        if (!m_playing)
        {
            // Not playing yet, queue this for prepare_to_play()'s startup drain instead of running now.
            m_pending_scene_ops.push_back({ id, scene_status::inactive });
            return;
        }

        GAMECOE_ASSERT_GUARD(meta->status == scene_status::active, "game::deactivate_scene(): scene is not active");

        std::erase(m_active_scenes, id);

        // Deactivating ends the freeze, a scene reactivated later starts unfrozen.
        if (m_entities.set_scene_frozen(id, false))
            logcoe::debug("game::deactivate_scene(): cleared the freeze on scene \"" + to_string(id) + "\"");

        const std::size_t paused_count = m_entities.set_scene_paused(id, true);

        meta->status = scene_status::inactive;

        logcoe::info("game::deactivate_scene(): deactivated scene \"" + to_string(id) + "\" (" +
                     std::to_string(paused_count) + " entities)");
    }

    void game::unload_scene(scene_id id)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::unload_scene(): called on a moved-from game");

        scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::unload_scene(): scene is not registered");

        if (!m_playing)
        {
            // Not playing yet, queue this for prepare_to_play()'s startup drain instead of running now.
            m_pending_scene_ops.push_back({ id, scene_status::unloaded });
            return;
        }

        GAMECOE_ASSERT_GUARD(meta->status != scene_status::unloaded, "game::unload_scene(): scene is already unloaded");

        std::erase(m_active_scenes, id);

        const std::string scene_name = to_string(id);

        std::size_t destroyed_count = 0;
        if (meta->status != scene_status::loaded)
        {
            std::vector<entity> entities_to_destroy = scene_entities(id);
            for (entity e : entities_to_destroy)
            {
                if (m_entities.valid(e))
                {
                    m_entities.destroy(e);
                    ++destroyed_count;
                }
            }
        }

        // A deactivated scene's pause has to be cleared, or a reload would start paused.
        m_entities.set_scene_paused(id, false);

        // A frozen scene's flag has to be cleared too, or a reload would start frozen.
        if (m_entities.set_scene_frozen(id, false))
            logcoe::debug("game::unload_scene(): cleared the freeze on scene \"" + scene_name + "\"");

        if (!soundcoe::unloadScene(scene_name))
            logcoe::debug("game::unload_scene(): soundcoe had nothing loaded for scene \"" + scene_name + "\"");

        meta->pending.clear();
        meta->status = scene_status::unloaded;

        logcoe::info("game::unload_scene(): unloaded scene \"" + scene_name + "\" (" + std::to_string(destroyed_count) +
                     " destroyed entities)");
    }

    void game::freeze_scene(scene_id id)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::freeze_scene(): called on a moved-from game");

        const scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::freeze_scene(): scene is not registered");
        GAMECOE_ASSERT_GUARD(meta->status == scene_status::active, "game::freeze_scene(): scene is not active");

        if (!m_entities.set_scene_frozen(id, true))
        {
            logcoe::debug("game::freeze_scene(): scene \"" + to_string(id) + "\" is already frozen, ignoring");
            return;
        }

        logcoe::info("game::freeze_scene(): froze scene \"" + to_string(id) + "\"");
        logcoe::debug("game::freeze_scene(): extract() and for_each() now skip the entities of scene \"" +
                      to_string(id) +
                      "\", systems that must still process it (rendering, camera) "
                      "should use extract_with_frozen()");
    }

    void game::unfreeze_scene(scene_id id)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::unfreeze_scene(): called on a moved-from game");

        const scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::unfreeze_scene(): scene is not registered");
        GAMECOE_ASSERT_GUARD(meta->status == scene_status::active, "game::unfreeze_scene(): scene is not active");

        if (!m_entities.set_scene_frozen(id, false))
        {
            logcoe::debug("game::unfreeze_scene(): scene \"" + to_string(id) + "\" is not frozen, ignoring");
            return;
        }

        logcoe::info("game::unfreeze_scene(): unfroze scene \"" + to_string(id) + "\"");
    }

    void game::freeze_scenes(std::initializer_list<scene_id> ids)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::freeze_scenes(): called on a moved-from game");

        for (scene_id id : ids)
            freeze_scene(id);
    }

    void game::unfreeze_scenes(std::initializer_list<scene_id> ids)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::unfreeze_scenes(): called on a moved-from game");

        for (scene_id id : ids)
            unfreeze_scene(id);
    }

    void game::freeze_all_except(scene_id keep)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::freeze_all_except(): called on a moved-from game");

        freeze_all_except(std::initializer_list<scene_id>{ keep });
    }

    void game::freeze_all_except(std::initializer_list<scene_id> keep)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::freeze_all_except(): called on a moved-from game");

        std::size_t frozen_count = 0;
        for (scene_id id : m_active_scenes)
        {
            if (std::ranges::contains(keep, id)) continue;
            if (m_entities.set_scene_frozen(id, true)) ++frozen_count;
        }

        logcoe::info("game::freeze_all_except(): froze " + std::to_string(frozen_count) + " scene(s)");
        if (frozen_count > 0)
            logcoe::debug("game::freeze_all_except(): extract() and for_each() now skip the entities of those scenes, "
                          "systems that must still process them (rendering, camera) "
                          "should use extract_with_frozen()");
    }

    void game::unfreeze_all()
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::unfreeze_all(): called on a moved-from game");

        std::size_t unfrozen_count = 0;
        for (const auto &entry : m_scenes)
            if (m_entities.set_scene_frozen(entry.first, false)) ++unfrozen_count;

        logcoe::info("game::unfreeze_all(): unfroze " + std::to_string(unfrozen_count) + " scene(s)");
    }

    bool game::is_scene_frozen(scene_id id) const
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::is_scene_frozen(): called on a moved-from game", false);

        GAMECOE_ASSERT_GUARD(has_scene(id), "game::is_scene_frozen(): scene is not registered", false);
        return m_entities.is_scene_frozen(id);
    }

    void game::prepare_to_play()
    {
        GAMECOE_ASSERT_GUARD(!m_playing, "game::play(): game is already playing");
        m_playing = true;

        for (const pending_scene_op &op : m_pending_scene_ops)
        {
            switch (op.target_status)
            {
                case scene_status::unloaded:
                    unload_scene(op.id);
                    break;
                case scene_status::loaded:
                    load_scene(op.id);
                    break;
                case scene_status::active:
                    activate_scene(op.id);
                    break;
                case scene_status::inactive:
                    deactivate_scene(op.id);
                    break;
            }
        }

        m_pending_scene_ops.clear();

        std::vector<systems::scheduler::hint> hints = std::move(m_system_hints);

        if (m_systems.empty())
            logcoe::warning("game::prepare_to_play(): no systems registered, only the engine's own systems will run");

        // Goes first, so the scheduler picks it as soon as everything it reads is written. Added last, every system
        // that reads world_transform would run before it.
        m_systems.insert(m_systems.begin(),
                         systems::create<const components::world_transform, const components::shape_collider,
                                         const components::collision_layer, const components::collision_callbacks>(
                             COLLISION_SYSTEM_NAME, systems::collision_system));

        // The other two are added last on purpose. When systems depend on each other the scheduler starts with
        // the earliest one, so a system that aims with world_transform runs first and its change shows in the same
        // frame.
        m_systems.push_back(
            systems::create<const components::transform, const components::parent, const components::children,
                            components::world_transform>(TRANSFORM_SYSTEM_NAME, systems::transform_system));
        m_systems.push_back(
            systems::create<const components::world_transform, const components::camera, components::camera_matrices>(
                CAMERA_SYSTEM_NAME, systems::camera_system));

        // Without this, a game's run_before(collision_system, x) can put collision_system in front of transform_system
        // when x writes transform, and contacts would be found on last frame's positions.
        hints.push_back({ TRANSFORM_SYSTEM_NAME, COLLISION_SYSTEM_NAME });

        std::vector<systems::scheduler::node> nodes;
        nodes.reserve(m_systems.size());
        for (const systems::entry &entry_ : m_systems)
            nodes.push_back({ entry_.name, entry_.reads, entry_.writes });

        systems::scheduler::result schedule = systems::scheduler::build_order(nodes, hints);
        log_schedule_diagnostics(schedule.diagnostics);

        std::vector<systems::entry> ordered;
        std::vector<std::string> ordered_names;
        ordered.reserve(m_systems.size());
        ordered_names.reserve(m_systems.size());
        for (std::size_t index : schedule.order)
        {
            ordered_names.push_back(m_systems[index].name);
            ordered.push_back(std::move(m_systems[index]));
        }
        m_systems = std::move(ordered);

        logcoe::debug(std::format("game::prepare_to_play(): system order: {}", join_names(ordered_names, ", ")));
    }

    void game::add_system(systems::entry &&entry_)
    {
        GAMECOE_ASSERT_GUARD(!m_playing, "game::register_system(): system cannot be registered during game::play()");
        GAMECOE_ASSERT_GUARD(static_cast<bool>(entry_.func), "game::register_system(): system function is null");
        GAMECOE_ASSERT_GUARD(!entry_.name.empty(), "game::register_system(): system name is empty");
        GAMECOE_ASSERT_GUARD(
            entry_.name != TRANSFORM_SYSTEM_NAME && entry_.name != COLLISION_SYSTEM_NAME &&
                entry_.name != CAMERA_SYSTEM_NAME,
            "game::register_system(): name is reserved for the engine (transform_system, collision_system, "
            "camera_system)");

        const bool duplicate = std::ranges::any_of(m_systems, [&entry_](const systems::entry &existing)
        { return existing.name == entry_.name; });

        if (duplicate)
        {
            logcoe::error(std::format("game::register_system(): system \"{}\" is already registered", entry_.name));
            assert(false && "game::register_system(): system name is already registered");
            return;
        }

        m_systems.push_back(std::move(entry_));
        logcoe::debug(std::format("game::register_system(): registered system \"{}\" (#{}, {} reads, {} writes)",
                                  m_systems.back().name, m_systems.size(), m_systems.back().reads.size(),
                                  m_systems.back().writes.size()));
    }

    void game::run_before(std::string first, std::string second)
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::run_before(): called on a moved-from game");
        GAMECOE_ASSERT_GUARD(!m_playing, "game::run_before(): hint cannot be added during game::play()");

        m_system_hints.push_back({ std::move(first), std::move(second) });
    }

    void game::run_systems()
    {
        for (systems::entry &entry : m_systems)
            entry.func(*this);

        // An entity can be queued twice, or destroyed before we get here
        for (entity e : m_destroy_queue)
            if (m_entities.valid(e)) m_entities.destroy(e);
        m_destroy_queue.clear();
    }

    void game::play()
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::play(): called on a moved-from game");
        GAMECOE_ASSERT_GUARD(!m_playing, "game::play(): game is already playing");

        prepare_to_play();

        while (m_window->active())
        {
            internal::update_delta_time();
            input::internal::update();

#if GAMECOE_USE_OPENGL
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
#endif
            run_systems();
            // Rendering wires in here later.

            soundcoe::update();
        }
    }

    void game::quit()
    {
        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::quit(): called on a moved-from game");

        if (!m_playing)
            logcoe::warning("game::quit(): called before play(), no frame will run");
        else
            logcoe::info("game::quit(): quitting");

        m_window->close();
    }
} // namespace gamecoe
