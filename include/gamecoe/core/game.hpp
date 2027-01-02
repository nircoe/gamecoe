#pragma once

#include <gamecoe/component/collision_layer.hpp>
#include <gamecoe/component/scene_tag.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/scene_id.hpp>
#include <gamecoe/core/window.hpp>
#include <gamecoe/entity/command_buffer.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/entity/entity.hpp>
#include <gamecoe/graphics/shape_batch.hpp>
#include <gamecoe/system/collision_system.hpp>
#include <gamecoe/system/scheduler.hpp>
#include <gamecoe/system/system.hpp>
#include <gamecoe/utils/colors.hpp>
#include <gamecoe/utils/error.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <gamecoe_config.hpp>
#include <array>
#include <cstdint>
#include <expected>
#include <flat_map>
#include <initializer_list>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#if GAMECOE_LOGGING
    #include <logcoe.hpp>
#endif

#if GAMECOE_AUDIO
    #include <soundcoe.hpp>
#endif

namespace gamecoe
{
    using scene_builder = void (*)(command_buffer &);

    enum class scene_status : std::uint8_t
    {
        unloaded,
        loaded,
        active,
        inactive
    };

    class game;

#if GAMECOE_BUILD_TESTS
    void test_prepare_to_play(game &g);
    void test_run_systems(game &g);
#endif

    class game
    {
        struct scene_metadata
        {
            command_buffer pending;
            scene_builder builder;
            std::int8_t layer;
            scene_status status = scene_status::unloaded;

            scene_metadata(scene_builder builder, std::int8_t layer) : builder(builder), layer(layer) { }
        };

        static_assert(
            std::is_nothrow_move_constructible_v<scene_metadata>,
            "scene_metadata must stay nothrow-movable - flat_map reallocation falls back to copying otherwise");

        struct pending_scene_op
        {
            scene_id id;
            scene_status target_status;
        };

        static_assert(std::is_nothrow_move_constructible_v<pending_scene_op>);

        gamecoe::entities m_entities;
        std::optional<gamecoe::window> m_window;
        std::optional<graphics::shape_batch> m_shape_batch;
        std::flat_map<scene_id, scene_metadata> m_scenes;
        std::vector<scene_id> m_active_scenes; // sorted by layer
        std::vector<pending_scene_op> m_pending_scene_ops;
        std::vector<systems::entry> m_systems;
        std::vector<systems::scheduler::hint> m_system_hints;
        std::vector<entity> m_destroy_queue;
        std::vector<internal::contact_pair> m_contact_pairs; // sorted by sides
        entity m_default_camera = entity::invalid();
        entity m_active_camera = entity::invalid();
        // Bit b of entry a is set when layers a and b don't collide.
        std::array<std::uint32_t, components::collision_layer::COUNT> m_separated_layers{};
        color m_background_color;
        bool m_playing = false;

        game(gamecoe::window &&main_window, graphics::shape_batch &&shape_batch, const color &background_color);
        scene_metadata *find_scene(scene_id id);
        const scene_metadata *find_scene(scene_id id) const;
        void insert_active_scene_sorted(scene_id id, std::int8_t layer);
        void prepare_to_play();
        void run_systems();
        void add_system(systems::entry &&entry_);

        friend void systems::collision_system(game &);

#if GAMECOE_BUILD_TESTS
        friend void test_prepare_to_play(game &);
        friend void test_run_systems(game &);
#endif

    public:
        game(const game &) = delete;
        game &operator=(const game &) = delete;
        game(game &&other) noexcept;
        game &operator=(game &&) = delete;
        ~game();

        [[nodiscard]] static std::expected<game, error> create(
            const std::string &title = "gamecoe",
            std::uint32_t width = 800,
            std::uint32_t height = 600,
            const color &background_color = colors::dark_slate_gray(),
            logcoe::LogLevel log_level = logcoe::LogLevel::DEBUG
#if GAMECOE_AUDIO
            ,
            const soundcoe::init_config &soundcoe_config = soundcoe::init_config{}
#endif
        );

        [[nodiscard]] gamecoe::entities &entities();
        [[nodiscard]] const gamecoe::entities &entities() const;
        [[nodiscard]] const gamecoe::window *window() const;

        // The camera made by create(), global, at z = +10. Nothing brings it back once it's lost, which happens when:
        // - the game destroys it
        // - it's parented to a scene entity and that scene is unloaded. A follow camera should be your own entity.
        // - entities().clear() is called. Set a new active camera after it.
        [[nodiscard]] entity default_camera() const;

        // The camera from set_active_camera() while it's active and has camera_matrices, otherwise the default camera.
        // entity::invalid() when neither can be used.
        [[nodiscard]] entity active_camera() const;

        // The entity needs camera_matrices. An inactive one takes over once it's active.
        // A camera created after camera_system ran draws that one frame with identity matrices.
        void set_active_camera(entity camera);

        [[nodiscard]] const color &background_color() const;
        void set_background_color(const color &background_color);

        void set_log_level(logcoe::LogLevel level);

        void create_scene(scene_id id, scene_builder builder, int layer = 0);
        void load_scene(scene_id id);
        void activate_scene(scene_id id);
        void deactivate_scene(scene_id id);
        void unload_scene(scene_id id);

        // Frozen scene: still active and rendered, but skipped by entities::extract() and for_each().
        // Only an active scene can be frozen. deactivate_scene() and unload_scene() unfreeze it.
        void freeze_scene(scene_id id);
        void unfreeze_scene(scene_id id);
        void freeze_scenes(std::initializer_list<scene_id> ids);
        void unfreeze_scenes(std::initializer_list<scene_id> ids);

        // Freezes every scene that is active right now except the kept ones. Scenes activated later are not frozen.
        void freeze_all_except(scene_id keep);
        void freeze_all_except(std::initializer_list<scene_id> keep);

        void unfreeze_all();
        [[nodiscard]] bool is_scene_frozen(scene_id id) const;

        [[nodiscard]] bool has_scene(scene_id id) const;
        [[nodiscard]] scene_status status(scene_id id) const;
        void set_scene_layer(scene_id id, int layer);
        [[nodiscard]] std::int8_t scene_layer(scene_id id) const;

        // Collision layers, 0 to 31. All of them collide by default, also with themselves. The order of a and b doesn't
        // matter. A change made in a collision callback counts from the next frame.
        void set_layers_collide(int a, int b, bool collide);
        [[nodiscard]] bool layers_collide(int a, int b) const;

        // Returns a snapshot of the scene's entities (active + inactive)
        [[nodiscard]] std::vector<entity> scene_entities(scene_id id) const;

        // Destroys e and its children after the last system of the frame. Use it inside an extract() loop, or when
        // others still need e this frame, and entities().destroy() elsewhere.
        // e keeps colliding until then. In a collision callback, also call deactivate(e) to stop that. Its components
        // stay readable, but it isn't drawn that frame and its children are deactivated too.
        // Don't call deactivate() inside an extract() loop, the loop skips one entity and visits e twice.
        // In a callback, other can already be dead. Check valid(other) before deactivate(other).
        void queue_destroy(entity e);

        template <typename... Comps>
        entity create_entity(scene_id id,
                             components::transform initial_transform = components::transform{},
                             Comps &&...comps);

        // Systems run once per frame, ordered by what they read and write (writers before readers).
        // Two writers of the same component keep registration order. Unrelated systems have no promised order.
        // Must be registered before play() starts. Names must be unique. "transform_system", "collision_system"
        // and "camera_system" are reserved, the engine adds its own when play() starts.
        template <typename... Components, typename Func>
        void register_system(std::string name, Func &&func);

        // Forces `first` to run before `second`, overriding the order derived from component access.
        // Names are checked when play() starts. Unknown names and contradictory hints are logged and skipped.
        void run_before(std::string first, std::string second);

        void play();

        // play() returns after the current frame, every system still runs in it. Called before play(), no frame runs.
        void quit();
    };

    template <typename... Components, typename Func>
    void game::register_system(std::string name, Func &&func)
    {
        static_assert((allowed_access<Components> && ...),
                      "game::register_system(): parent, children, scene_tag and world_transform are read-only, "
                      "register them as const");

        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::register_system(): called on a moved-from game");
        add_system(systems::create<Components...>(std::move(name), std::forward<Func>(func)));
    }

    template <typename... Comps>
    entity game::create_entity(scene_id id, components::transform initial_transform, Comps &&...comps)
    {
        static_assert((!std::is_same_v<std::decay_t<Comps>, components::scene_tag> && ...),
                      "game::create_entity(): scene_tag is stamped from the scene_id argument, don't pass one");
        static_assert((!std::is_same_v<std::decay_t<Comps>, components::transform> && ...),
                      "game::create_entity(): transform is a built-in component, use the initial_transform parameter");
        static_assert((!std::is_same_v<std::decay_t<Comps>, components::world_transform> && ...),
                      "game::create_entity(): world_transform is written by transform_system, don't pass one");
        static_assert((!hierarchy_component<std::decay_t<Comps>> && ...),
                      "game::create_entity(): hierarchy components are managed - use entities::set_parent() instead");

        GAMECOE_ASSERT_GUARD(m_window.has_value(), "game::create_entity(): called on a moved-from game",
                             entity::invalid());

        const scene_metadata *meta = find_scene(id);
        GAMECOE_ASSERT_GUARD(meta != nullptr, "game::create_entity(): scene is not registered", entity::invalid());
        // entities can only be created into an active scene.
        GAMECOE_ASSERT_GUARD(meta->status == scene_status::active, "game::create_entity(): scene is not active",
                             entity::invalid());

        entity e = m_entities.create(std::move(initial_transform), id);
        (m_entities.add_component<std::decay_t<Comps>>(e, std::forward<Comps>(comps)), ...);
        return e;
    }
} // namespace gamecoe
