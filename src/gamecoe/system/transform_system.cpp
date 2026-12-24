#include <gamecoe/component/parent_child.hpp>
#include <gamecoe/component/transform.hpp>
#include <gamecoe/component/world_transform.hpp>
#include <gamecoe/core/game.hpp>
#include <gamecoe/entity/component_pool.hpp>
#include <gamecoe/entity/entities.hpp>
#include <gamecoe/entity/entity.hpp>
#include <gamecoe/system/transform_system.hpp>
#include <gamecoe/utils/error_handler.hpp>
#include <glm/glm.hpp>
#include <cstddef>
#include <vector>

namespace gamecoe
{
    namespace systems
    {
        void transform_system(game &g)
        {
            entities &ents = g.entities();
            const component_pool<components::transform> *transforms = ents.find_pool<components::transform>();
            component_pool<components::world_transform> *worlds = ents.find_pool<components::world_transform>();
            if (!transforms || !worlds) return;

            // One dense index is used for both pools. entities keeps them in the same order by always adding,
            // removing and moving the two components together.
            GAMECOE_ASSERT_GUARD(transforms->size() == worlds->size() &&
                                     transforms->active_size() == worlds->active_size(),
                                 "systems::transform_system(): transform and world_transform pools don't match");

            const component_pool<components::parent> *parents = ents.find_pool<components::parent>();
            const component_pool<components::children> *children = ents.find_pool<components::children>();

            const components::transform *locals = transforms->begin();
            components::world_transform *world = worlds->begin();
            const std::size_t active_count = transforms->active_size();

            std::vector<std::size_t> pending;
            for (std::size_t i = 0; i < active_count; ++i)
            {
                const entity e = transforms->get_entity_at_index(i);
                if (parents && parents->contains(e)) continue;

                world[i].model_matrix = locals[i].local_matrix();
                if (children && children->contains(e)) pending.push_back(i);
            }

            while (!pending.empty())
            {
                const std::size_t parent_index = pending.back();
                pending.pop_back();

                const components::children *kids = children->try_get(transforms->get_entity_at_index(parent_index));
                if (!kids) continue;

                for (entity child : kids->handles)
                {
                    const components::transform *local = transforms->try_get(child);
                    if (!local) continue;

                    const std::size_t index = static_cast<std::size_t>(local - locals);
                    if (index >= active_count) continue; // inactive, and so is everything below it

                    world[index].model_matrix = world[parent_index].model_matrix * local->local_matrix();
                    pending.push_back(index);
                }
            }
        }
    } // namespace systems
} // namespace gamecoe
