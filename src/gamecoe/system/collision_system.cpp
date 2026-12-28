#include <gamecoe/component/collision_callbacks.hpp>
#include <gamecoe/component/collision_layer.hpp>
#include <gamecoe/component/shape_collider.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/system/collision_system.hpp>
#include <gamecoe/utils/collision.hpp>
#include <gamecoe/utils/shape.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace gamecoe
{
    namespace
    {
        using layer_table = std::array<std::uint32_t, components::collision_layer::COUNT>;
        using callback_member = components::collision_callback components::collision_callbacks::*;

        enum class event : std::uint8_t
        {
            none,
            end,
            begin,
            continuous
        };

        struct collider
        {
            const glm::mat4 *model;
            glm::vec3 min;
            glm::vec3 max;
            std::uint32_t layer_bit;
            std::uint32_t separated_layers;
            entity self;
            shape kind;
            bool has_callbacks;
        };

        struct tracked_pair
        {
            internal::contact_pair pair;
            glm::vec3 normal{};
            float depth = 0.0f;
            std::array<event, 2> next{};
        };

        const std::array<entity, 2> &sides_of(const tracked_pair &tracked)
        {
            return tracked.pair.sides;
        }

        bool is_finite(const glm::vec3 &v)
        {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        }

        void set_bounds(collider &c)
        {
            const glm::vec3 x(glm::abs((*c.model)[0]));
            const glm::vec3 y(glm::abs((*c.model)[1]));
            const glm::vec3 position((*c.model)[3]);
            const glm::vec3 half((x.x + y.x) * 0.5f, (x.y + y.y) * 0.5f, glm::length(glm::vec3((*c.model)[2])) * 0.5f);

            // find_contact() rounds differently and takes a slightly stretched circle as round. The boxes are a bit
            // bigger, so they never drop a pair that it accepts.
            const float flat_margin = 1e-4f * (half.x + half.y);
            const glm::vec3 margin = glm::vec3(flat_margin, flat_margin, 1e-4f * half.z) +
                                     4.0f * std::numeric_limits<float>::epsilon() * glm::abs(position);

            c.min = position - half - margin;
            c.max = position + half + margin;
        }

        std::vector<collider> collect_colliders(const entities &ents, const layer_table &separated_layers)
        {
            std::vector<collider> colliders;
            for (auto [e, world, shape_] : ents.extract<components::world_transform, components::shape_collider>())
            {
                if (shape_.kind == shape::box || shape_.kind == shape::sphere) continue;

                const components::collision_layer *layer_ = ents.get_component<components::collision_layer>(e);
                const std::uint8_t layer = layer_ ? layer_->layer : 0;

                // No log for a bad collider, it would repeat every frame
                const bool has_shape = shape_.kind != shape::invalid;
                assert(has_shape && "systems::collision_system(): shape_collider has an invalid shape");
                const bool has_layer = layer < separated_layers.size();
                assert(has_layer && "systems::collision_system(): collision_layer is above 31");
                if (!has_shape || !has_layer) continue;

                const components::collision_callbacks *callbacks =
                    ents.get_component<components::collision_callbacks>(e);

                collider c{ .model = &world.model_matrix,
                            .min{},
                            .max{},
                            .layer_bit = 1U << layer,
                            .separated_layers = separated_layers[layer],
                            .self = e,
                            .kind = shape_.kind,
                            .has_callbacks = callbacks != nullptr };
                set_bounds(c);

                // A NaN would break the sort
                const bool has_bounds = is_finite(c.min) && is_finite(c.max);
                assert(has_bounds && "systems::collision_system(): world_transform is not finite");
                if (has_bounds) colliders.push_back(c);
            }
            return colliders;
        }

        // The sweep already checked one of x and y. Checking both is cheaper than picking the other one.
        bool can_collide(const collider &a, const collider &b)
        {
            return (a.has_callbacks || b.has_callbacks) && (a.separated_layers & b.layer_bit) == 0 &&
                   a.min.x <= b.max.x && b.min.x <= a.max.x && a.min.y <= b.max.y && b.min.y <= a.max.y &&
                   a.min.z <= b.max.z && b.min.z <= a.max.z;
        }

        std::vector<tracked_pair> find_touching(std::vector<collider> colliders)
        {
            std::vector<tracked_pair> touching;
            if (colliders.empty()) return touching;

            glm::vec3 lowest = colliders.front().min;
            glm::vec3 highest = lowest;
            for (const collider &c : colliders)
            {
                lowest = glm::min(lowest, c.min);
                highest = glm::max(highest, c.min);
            }
            const glm::vec3 spread = highest - lowest;
            const glm::length_t axis = spread.x >= spread.y ? 0 : 1;

            std::ranges::sort(colliders, {}, [axis](const collider &c) { return c.min[axis]; });

            for (std::size_t i = 0; i < colliders.size(); ++i)
            {
                for (std::size_t j = i + 1; j < colliders.size(); ++j)
                {
                    if (colliders[j].min[axis] > colliders[i].max[axis]) break;
                    if (!can_collide(colliders[i], colliders[j])) continue;

                    const auto [a, b] = std::minmax(colliders[i], colliders[j], [](const collider &l, const collider &r)
                    { return l.self < r.self; });
                    const std::optional<collision::contact> found =
                        collision::find_contact(a.kind, *a.model, b.kind, *b.model);
                    if (!found) continue;

                    touching.push_back({ .pair{ .sides{ a.self, b.self } },
                                         .normal = found->normal,
                                         .depth = found->depth,
                                         .next{ event::begin, event::begin } });
                }
            }

            std::ranges::sort(touching, {}, sides_of);
            return touching;
        }

        bool is_any_frozen(const entities &ents, const std::array<entity, 2> &sides)
        {
            return ents.is_frozen(sides[0]) || ents.is_frozen(sides[1]);
        }

        // Adds last frame's pairs to the ones that touch now, and picks the next event of each side.
        void add_previous(const entities &ents,
                          std::vector<tracked_pair> &pairs,
                          const std::vector<internal::contact_pair> &previous)
        {
            std::vector<tracked_pair> apart;
            for (const internal::contact_pair &old : previous)
            {
                const auto it = std::ranges::lower_bound(pairs, old.sides, {}, sides_of);
                if (it != pairs.end() && it->pair.sides == old.sides)
                {
                    it->pair.open = old.open;
                    for (std::size_t i = 0; i < old.sides.size(); ++i)
                        if (old.open[i]) it->next[i] = event::continuous;
                    continue;
                }

                // A frozen or paused side wasn't tested, so its contact may still be there
                tracked_pair tracked{ .pair = old };
                const bool frozen = is_any_frozen(ents, old.sides);
                for (std::size_t i = 0; i < old.sides.size(); ++i)
                {
                    if (!ents.valid(old.sides[i]))
                        tracked.pair.open[i] = false;
                    else if (old.open[i] && !frozen && !ents.is_paused(old.sides[i]))
                        tracked.next[i] = event::end;
                }
                apart.push_back(tracked);
            }

            const auto touching_count = static_cast<std::ptrdiff_t>(pairs.size());
            pairs.append_range(apart);
            std::ranges::inplace_merge(pairs, pairs.begin() + touching_count, {}, sides_of);
        }

        bool is_collidable(const entities &ents, entity e)
        {
            return ents.has_component<components::shape_collider>(e) && ents.is_active(e);
        }

        // Earlier callbacks can change anything, so the pair is checked again here. Both calls are picked before the
        // first one runs, and then only a destroyed entity misses its call.
        void call_pair(game &g, tracked_pair &tracked, event kind, callback_member member)
        {
            const entities &ents = g.entities();
            const std::array<entity, 2> &sides = tracked.pair.sides;

            if (is_any_frozen(ents, sides)) return;
            if (kind != event::end && !(is_collidable(ents, sides[0]) && is_collidable(ents, sides[1]))) return;

            std::array<components::collision_callback, 2> calls{};
            for (std::size_t i = 0; i < sides.size(); ++i)
            {
                if (tracked.next[i] != kind) continue;
                if (ents.is_paused(sides[i])) continue; // stays open, on_end waits for the resume

                tracked.pair.open[i] = kind != event::end;
                if (!ents.valid(sides[i]) || !ents.is_active(sides[i])) continue;

                const auto *callbacks = ents.get_component<components::collision_callbacks>(sides[i]);
                if (callbacks) calls[i] = callbacks->*member;
            }

            for (std::size_t i = 0; i < sides.size(); ++i)
            {
                if (!calls[i] || !ents.valid(sides[i])) continue;

                calls[i](g, collision::hit{ .self = sides[i],
                                            .other = sides[1 - i],
                                            .normal = i == 0 ? tracked.normal : -tracked.normal,
                                            .depth = tracked.depth });
            }
        }
    } // namespace

    namespace systems
    {
        void collision_system(game &g)
        {
            const entities &ents = g.entities();
            std::vector<tracked_pair> pairs = find_touching(collect_colliders(ents, g.m_separated_layers));
            add_previous(ents, pairs, g.m_contact_pairs);

            // No pool is walked and no component pointer is kept from here on
            for (const auto &[kind, member] :
                 { std::pair{ event::end, &components::collision_callbacks::on_end },
                   std::pair{ event::begin, &components::collision_callbacks::on_begin },
                   std::pair{ event::continuous, &components::collision_callbacks::on_continuous } })
            {
                for (tracked_pair &tracked : pairs)
                    if (std::ranges::contains(tracked.next, kind)) call_pair(g, tracked, kind, member);
            }

            g.m_contact_pairs.clear();
            for (const tracked_pair &tracked : pairs)
                if (std::ranges::contains(tracked.pair.open, true)) g.m_contact_pairs.push_back(tracked.pair);
        }
    } // namespace systems
} // namespace gamecoe
